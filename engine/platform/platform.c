/*
 * engine/platform/platform.c -- SDL3 window, keyboard, gamepads, the mouse
 * as the stylus, frame pacer, audio device.
 *
 * See platform.h for the contract and for where the numbers come from.
 * Three things in here are decisions rather than transcription, and each is
 * commented where it is made: the pixel format the textures are created
 * with, the way the pacer accumulates the frame period's remainder, and the
 * screenshot being taken at 1x from the port's own buffers rather than read
 * back out of the renderer.
 */

#define SDL_MAIN_HANDLED   /* eidos owns main(); SDL_main.h defines no main */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "../access/hooks.h"
#include "../g3d/picture.h"
#include "icon_rgba.h"
#include "input.h"
#if defined(__wasm__)
#include "wasm_host.h"
#endif
#include "mod_panel_draw.h"
#include "platform.h"
#include "plat_embed.h"
#include "plat_fps.h"
#include "plat_gpu.h"
#include "hw3d.h"
#include "plat_thread.h"
#include "vita_step.h"
#include "prof.h"
#include "settings.h"
#if defined(__vita__)
#include "hw3d.h"
#endif
#include "ui.h"
#include "ui_lang.h"

#define MAX_PADS 8

#define SCREEN_W EIDOS_DS_SCREEN_WIDTH
#define SCREEN_H EIDOS_DS_SCREEN_HEIGHT
#define SCREEN_PIXELS (SCREEN_W * SCREEN_H)


struct EidosPlatform {
    SDL_Window   *window;
    SDL_Renderer *renderer;        /* NULL when the GPU presenter runs      */
    EidosGpu     *gl;              /* the GPU backend (plat_gpu.h)          */
    SDL_Texture  *tex[2];          /* 0 = top, 1 = bottom */
    u8           *shadow[2];       /* the last buffer uploaded to each      */
    SDL_Texture  *pre[2];          /* nearest pre-scale targets             */
    int pre_w[2], pre_h[2];
    int tex_n[2];                  /* internal multiple of each tex/shadow  */

    /* the run-status panel: the port's own picture, beside the screens */
    SDL_Texture  *panel_tex;       /* the software path's texture for it    */
    int panel_tex_w, panel_tex_h;
    u32 panel_gen;                 /* the model's generation last uploaded  */
    int panel_gen_ok;              /* ... and whether there was one         */
    int panel_w, panel_h;          /* the picture's size last uploaded      */

    /* the one-screen layout (EIDOS_LAYOUT_ONE): what the interface layer
     * asked the presenter to show this frame, and the mouse */
    EidosUiView ui_view;           /* mode FALLBACK until a view is set      */
    u32  ui_gen;                   /* the canvas generation last uploaded    */
    int  ui_gen_ok;
    int  ui_cw, ui_ch, ui_ck;      /* the canvas shown: size and scale       */
    int  ui_csub;                  /* ... and its buffer's pixels a canvas pixel */
    u32  ui_ov_gen;                /* the same for the layer over the canvas */
    int  ui_ov_ok, ui_ov_w, ui_ov_h;   /* (eidos_platform_set_ui_over)       */
    const struct EidosUiCanvas *ui_canvas;  /* ... itself, this frame's; NULL none */
    int  m_pressed, m_released, m_rpressed, m_wheel;   /* this pump's edges  */
    /* the phone's on-screen controller (engine/ui/touchpad.c): its controls
     * in output pixels, the fingers on them, and the touch-made mouse press
     * that began on one (no tap on the interface, no stylus) */
    EidosTouchControl tc[EIDOS_TOUCH_CONTROLS_MAX];
    int  tc_n;
    struct { SDL_FingerID id; int on; int ctl; u32 keys; u32 down_at; int x, y; } finger[EIDOS_TOUCH_FINGERS];
    u32  touch_keys;
    u32  touch_pump;                /* pumps counted, for a tap's least hold */
    int  m_swallow;
    /* two fingers off the controller: the one that walks (it went down on the left half of a field that asked
     * for it, eidos_platform_touch_world_stick), and the one that is the pointer while the other is held */
    struct { SDL_FingerID id; int on; int ax, ay; int x, y; } world_f;
    struct { SDL_FingerID id; int on; int x, y; int pressed, released; } ui_f;

    int layout;
    int gap;
    int swap;
    int pixel_scale;            /* 0 auto, else exactly N (settings)    */
    int display_mode;
    int win_x, win_y;               /* windowed position, kept across fullscreen */
    SDL_DisplayID full_on;          /* the display exclusive fullscreen took, 0: none */
    int presented;                  /* a frame has been drawn at least once  */
    int resend;                     /* the GPU was made again: both screens go up (gpu_recover) */
    int arr_w, arr_h;               /* the arrangement's size last seen      */
    SDL_ThreadID owner;             /* the thread that made the window and GL context */
    int pend_display, pend_layout;  /* a change asked for from another thread  */
    int pd_mode, pd_w, pd_h, pl_layout, pl_swap, pl_gap;
    EidosKeyBinding *keymap_own;    /* set by eidos_platform_set_bindings    */
    EidosPadBinding *padmap_own;
    int swallow_sc;                 /* a key held after Alt+Enter, not a press */
    /* typing for the one-screen layout's name entry (eidos_platform_text_mode):
     * the keyboard's letters are text, not buttons; the arrows still move */
    int text_mode;
    int fast_held, fast_on;         /* fast forward's control is held; fast forward is on (held, or toggled) */
    int pad_last;                   /* the last input came from a pad      */
    unsigned long long pad_owns_until;  /* SDL_GetTicks: a pad is in use until
                                       then, and the keyboard waits (see
                                       PAD_OWNS_MS)                        */
    int touch_last;                 /* ... from a touch screen (no pad, no
                                       keys): the hints show the DS's own
                                       button letters, no brand            */
    int pad_type;                   /* that pad's SDL_GamepadType          */
    int face_default;               /* A, B, X, Y are on the shipped buttons */
    int pad_custom;                 /* the player has bound the pad: no swap */
    char text[128];
    int text_len;
    int cap_state;                  /* EIDOS_CAPTURE_*                       */
    EidosCaptured cap;

    const EidosKeyBinding *keymap;
    u32   keymap_count;
    const EidosPadBinding *padmap;
    u32   padmap_count;
    SDL_Gamepad *pads[MAX_PADS];
    int   pad_subsystem;            /* SDL_INIT_GAMEPAD is up                */
    int   pad_gone;                 /* one was unplugged at this pump        */
    unsigned long long pad_new;     /* one was plugged in: until when it is told (SDL_GetTicks) */
    int   rs_way[MAX_PADS];         /* the way each right stick is out, 0 none */
    u32   pad_ctl[2];               /* the pads' own controls (input.h)      */

    int touch_down;                 /* the stylus, bottom-screen pixels      */
    int touch_x, touch_y;

    u32 kb_tapped, pad_tapped;      /* buttons that went down since the last pump, by device: one let go again before
                                     * the pump is held for it, or the game would never see the press */
    u32 pad_word;                   /* the pads' buttons at the last pump    */
    int between;                    /* this pump is not a tick's (eidos_platform_pump_between) */
    u32 buttons;
    u32 buttons_prev;
    u32 pad_buttons;                /* those a pad holds, and BW_PAD_* (input.h) */
    u32 pad_flags;
    u32 buttons_pressed;
    int quit;
    int shot_request;

    /* the pacer */
    u64 perf_freq;
    u64 perf_start;
    u64 next_ns;
    u64 period_rem;     /* accumulated 1/EIDOS_DS_SYSTEM_CLOCK-ths of a ns */
    int paced;          /* has the first boundary been set                 */
    u32 late_frames;
    u32 lag_frames;      /* whole frames the schedule lagged at the last wait */
    float refresh_hz;    /* the window's display, 0 when not read yet      */
    int vsync_k;         /* refresh / 60 when it is a whole multiple, or 0  */
    int vsync_on;        /* what the backend was last told                  */
    int vsync_free;      /* the field shows a picture for each refresh of a display
                            whose rate is no multiple of the tick (boot/refresh.c) */

    /* audio */
    SDL_AudioStream  *audio_dev;    /* the stream bound to the device        */
    EidosAudioFn      audio_fn;
    void             *audio_user;
    u64               audio_frames;
    int               volume;       /* percent                               */
    int               mute_unfocused;
    int               audio_muted;  /* window thread */
    SDL_AtomicInt     audio_level;  /* percent and mute bit for the audio worker */
    int               audio_push;
    /* push mode: the device's own rate, and the resampler's state (the
     * last four input frames and the fractional input position). */
    int               dev_rate;
    double            rs_pos;
    s16               rs_hist[4][2];
    const struct G2dGpuFrame *gpu2d_frame[2]; /* the GPU composes the screen at the present */
    int screen3d;               /* the screen the frame's 3D is on (EidosUiView.follow_3d) */
};

/* ------------------------------------------------------------------ */
/* Keyboard                                                            */
/* ------------------------------------------------------------------ */

/*
 * Physical key positions (SDL_Scancode), so the defaults land on the same
 * keys on a keyboard that is not QWERTY.  The d-pad is the arrow cluster
 * under the right hand and the four face buttons are the Z X A S block under
 * the left, which is the arrangement every DS-era PC control scheme settled
 * on.  No scancode is bound twice: a table that names one key for two
 * buttons would press both, since the word is rebuilt from the whole table.
 */
static const EidosKeyBinding k_default_keymap[] = {
    { SDL_SCANCODE_UP,        EIDOS_PAD_UP },
    { SDL_SCANCODE_DOWN,      EIDOS_PAD_DOWN },
    { SDL_SCANCODE_LEFT,      EIDOS_PAD_LEFT },
    { SDL_SCANCODE_RIGHT,     EIDOS_PAD_RIGHT },
    { SDL_SCANCODE_X,         EIDOS_PAD_A },
    { SDL_SCANCODE_Z,         EIDOS_PAD_B },
    { SDL_SCANCODE_S,         EIDOS_PAD_X },
    { SDL_SCANCODE_A,         EIDOS_PAD_Y },
    { SDL_SCANCODE_Q,         EIDOS_PAD_L },
    { SDL_SCANCODE_E,         EIDOS_PAD_R },
    { SDL_SCANCODE_RETURN,    EIDOS_PAD_START },
    { SDL_SCANCODE_RSHIFT,    EIDOS_PAD_SELECT },
    { SDL_SCANCODE_BACKSPACE, EIDOS_PAD_SELECT },
    { SDL_SCANCODE_TAB,       EIDOS_PAD_FAST },
};

const EidosKeyBinding *eidos_default_keymap(u32 *count)
{
    if (count != NULL) {
        *count = (u32)(sizeof(k_default_keymap) / sizeof(k_default_keymap[0]));
    }
    return k_default_keymap;
}

/* The key is a button now: not the Return of Alt+Enter, and while the player types only the arrows. */
static int key_plays(const EidosPlatform *p, int sc)
{
    return sc != p->swallow_sc && (!p->text_mode || sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN ||
                                   sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT);
}

/*
 * The word is rebuilt from the whole table on every pump rather than toggled
 * per key event, so a binding table may name several keys for one button
 * (Backspace and Right Shift are both SELECT) and a key held across a focus
 * change cannot leave a bit stuck down.
 */
static u32 read_keyboard(const EidosPlatform *p)
{
    const bool *keys = SDL_GetKeyboardState(NULL);
    u32 word = 0;
    u32 i;

    if (keys == NULL) {
        return 0;
    }
    for (i = 0; i < p->keymap_count; i++) {
        int sc = p->keymap[i].scancode;
        if (sc > 0 && sc < SDL_SCANCODE_COUNT && key_plays(p, sc) && (keys[sc] || eidos_embed_key(sc))) {
            word |= p->keymap[i].button;
        }
    }
    return word;
}

/* The buttons of one key, for its press (kb_tapped). */
static u32 key_buttons(const EidosPlatform *p, int sc)
{
    u32 word = 0;
    u32 i;

    for (i = 0; i < p->keymap_count && key_plays(p, sc); i++) {
        if (p->keymap[i].scancode == sc) {
            word |= p->keymap[i].button;
        }
    }
    return word;
}

/* ------------------------------------------------------------------ */
/* Gamepads                                                            */
/* ------------------------------------------------------------------ */

/*
 * Positional: SDL's face buttons are named by position (south, east, west,
 * north) on every pad, and the DS's A/B/X/Y are east/south/north/west, so
 * each DS button lands where it sits on a DS.  The left stick doubles the d-pad and the triggers double
 * the shoulders, past half their travel.
 */
static const EidosPadBinding k_default_padmap[] = {
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_EAST,            EIDOS_PAD_A },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_SOUTH,           EIDOS_PAD_B },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_NORTH,           EIDOS_PAD_X },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_WEST,            EIDOS_PAD_Y },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,  EIDOS_PAD_L },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, EIDOS_PAD_R },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_START,         EIDOS_PAD_START },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_BACK,          EIDOS_PAD_SELECT },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_DPAD_UP,       EIDOS_PAD_UP },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_DPAD_DOWN,     EIDOS_PAD_DOWN },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_DPAD_LEFT,     EIDOS_PAD_LEFT },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,    EIDOS_PAD_RIGHT },
    { EIDOS_PADBIND_AXIS_NEG, SDL_GAMEPAD_AXIS_LEFTY,         EIDOS_PAD_UP },
    { EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_LEFTY,         EIDOS_PAD_DOWN },
    { EIDOS_PADBIND_AXIS_NEG, SDL_GAMEPAD_AXIS_LEFTX,         EIDOS_PAD_LEFT },
    { EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_LEFTX,         EIDOS_PAD_RIGHT },
    { EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,   EIDOS_PAD_L },
    { EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,  EIDOS_PAD_R },
    { EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_RIGHT_STICK,    EIDOS_PAD_FAST },
};

/* Half an axis's travel (SDL axes run -32768..32767, triggers 0..32767). */
#define PAD_AXIS_THRESHOLD 16384

/*
 * One device at a time.  A pad in use owns the game's buttons: the keyboard's
 * bindings reach the game again PAD_OWNS_MS after the pad's last button or
 * stick movement.  Some systems send a pad's presses as keys as well as pad
 * buttons: Steam's desktop layout (a Steam Deck running a program outside
 * Steam's game mode turns the D-pad into the arrow keys and A into Enter),
 * the Deck's own keyboard mode before Steam starts, remapping tools.  The two
 * copies of one press arrive a few milliseconds apart, so the game saw the
 * press, a release and the press again (#30, #32).  A player who puts the
 * pad down and types gets the keyboard back at once after the pause.
 */
#define PAD_OWNS_MS 400
#define PAD_NEW_MS  250             /* for a frame of the game to see it, whatever its pace */

u32 eidos_platform_merge_input(u32 keyboard, u32 pads, unsigned long long now_ms,
                               unsigned long long *pad_owns_until)
{
    if (pads != 0u) {
        /* held: the pad stays in use (a button held from before the window
         * had the focus sends no event) */
        *pad_owns_until = now_ms + PAD_OWNS_MS;
    }
    return pads | (now_ms < *pad_owns_until ? 0u : keyboard);
}

const EidosPadBinding *eidos_default_padmap(u32 *count)
{
    if (count != NULL) {
        *count = (u32)(sizeof(k_default_padmap) / sizeof(k_default_padmap[0]));
    }
    return k_default_padmap;
}

static SDL_JoystickID pad_id(SDL_Gamepad *gc)
{
    return SDL_GetGamepadID(gc);
}

static void pad_open(EidosPlatform *p, SDL_JoystickID id)
{
    SDL_Gamepad *gc;
    int i, slot = -1;

    if (!SDL_IsGamepad(id)) {
        return;
    }
    for (i = 0; i < MAX_PADS; i++) {
        if (p->pads[i] == NULL) {
            if (slot < 0) {
                slot = i;
            }
        } else if (pad_id(p->pads[i]) == id) {
            return;                     /* already open                     */
        }
    }
    if (slot < 0) {
        return;
    }
    gc = SDL_OpenGamepad(id);
    if (gc != NULL) {
        p->pads[slot] = gc;
        p->pad_new = SDL_GetTicks() + PAD_NEW_MS;
        if (!p->pad_last && ACC_ASK(acc_on)) {
            p->pad_type = (int)SDL_GetGamepadTypeForID(id);     /* its names are said before its first press */
        }
    }
}

/* A key of the game's that a pad in use holds back (PAD_OWNS_MS) is no command either: it may be the pad's own
 * press, sent a second time as a key. */
static int key_held_back(const EidosPlatform *p, int scancode)
{
    u32 i;

    for (i = 0; i < p->keymap_count && SDL_GetTicks() < p->pad_owns_until; i++) {
        if (p->keymap[i].scancode == scancode) {
            return 1;
        }
    }
    return 0;
}

static void pad_close(EidosPlatform *p, SDL_JoystickID id)
{
    int i;

    for (i = 0; i < MAX_PADS; i++) {
        if (p->pads[i] != NULL && pad_id(p->pads[i]) == id) {
            SDL_CloseGamepad(p->pads[i]);
            p->pads[i] = NULL;
            p->pad_gone = 1;
        }
    }
}

int eidos_platform_pads(const EidosPlatform *p)
{
    int i, n = 0;

    if (p == NULL) {
        return 0;
    }
    for (i = 0; i < MAX_PADS; i++) {
        n += p->pads[i] != NULL;
    }
    return n;
}

static int pad_binding_held(SDL_Gamepad *gc, const EidosPadBinding *b)
{
    int v;

    if (b->kind == EIDOS_PADBIND_BUTTON) {
        return b->index >= 0 && b->index < SDL_GAMEPAD_BUTTON_COUNT &&
               SDL_GetGamepadButton(gc, (SDL_GamepadButton)b->index);
    }
    if (b->index < 0 || b->index >= SDL_GAMEPAD_AXIS_COUNT) {
        return 0;
    }
    v = SDL_GetGamepadAxis(gc, (SDL_GamepadAxis)b->index);
    if (b->kind == EIDOS_PADBIND_AXIS_POS) {
        return v >= PAD_AXIS_THRESHOLD;
    }
    if (b->kind == EIDOS_PADBIND_AXIS_NEG) {
        return v <= -PAD_AXIS_THRESHOLD;
    }
    return 0;
}

/*
 * The shipped face buttons sit where the DS has them (A east, B south), as
 * on Nintendo's pads.  On a pad whose bottom button confirms (Xbox's A,
 * PlayStation's cross) the shipped binding turns to that pad's habit: A
 * south, B east, X west, Y north.  A binding the player made stands as set.
 */
static int pad_bottom_confirms(int type)
{
    switch (type) {
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return 0;
    default:
        return 1;
    }
}

/* Whether A, B, X and Y are bound exactly as shipped (k_default_padmap).
 * Once the player has bound the pad themselves (pad_custom) the bindings
 * are theirs even when they equal the shipped ones: a player who set the
 * DS's own layout by hand saw the swap come back with the last button
 * they bound and undo A and B (#28). */
static void note_face_default(EidosPlatform *p)
{
    static const u32 face[4] = { EIDOS_PAD_A, EIDOS_PAD_B, EIDOS_PAD_X, EIDOS_PAD_Y };
    static const int want[4] = { SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH,
                                 SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST };
    int f, seen[4] = { 0, 0, 0, 0 };
    u32 i;

    p->face_default = 0;
    if (p->pad_custom) {
        return;
    }
    for (i = 0; i < p->padmap_count; i++) {
        for (f = 0; f < 4; f++) {
            if (p->padmap[i].button != face[f]) {
                continue;
            }
            if (p->padmap[i].kind != EIDOS_PADBIND_BUTTON || p->padmap[i].index != want[f] || seen[f]) {
                return;
            }
            seen[f] = 1;
        }
    }
    p->face_default = seen[0] && seen[1] && seen[2] && seen[3];
}

/* A binding as it reads on a pad of `type`. */
static EidosPadBinding pad_binding_for(const EidosPlatform *p, const EidosPadBinding *b, int type)
{
    EidosPadBinding r = *b;

    if (p->face_default && pad_bottom_confirms(type) && r.kind == EIDOS_PADBIND_BUTTON &&
        r.index >= SDL_GAMEPAD_BUTTON_SOUTH && r.index <= SDL_GAMEPAD_BUTTON_NORTH) {
        r.index ^= 1;           /* south <-> east, west <-> north */
    }
    return r;
}

/* engine/ui/core/: EIDOS_DEBUG_BATTLE has started its battle (absent from
 * builds without the interface) */
extern int eidos_ui_debug_battle_started(void) __attribute__((weak));

static int forced_pad_family(void);

int eidos_platform_face_swap(const EidosPlatform *p)
{
    int f = forced_pad_family();

    if (f >= 0) {
        return p != NULL && p->face_default && f != 5 && f != 6;   /* (Switch and GameCube confirm on the right) */
    }
    return p != NULL && p->face_default && pad_bottom_confirms(p->pad_type);
}

void eidos_platform_set_pad_custom(EidosPlatform *p, int on)
{
    if (p == NULL) {
        return;
    }
    p->pad_custom = on != 0;
    note_face_default(p);
}

static int is_left_trigger(const EidosPadBinding *b)
{
    return b->kind == EIDOS_PADBIND_AXIS_POS && b->index == SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
}

int eidos_platform_speech_trigger(const EidosPlatform *p)
{
    int k, pads = 0, with = 0;
    u32 i;

    if (p == NULL || !ACC_ASK(acc_on)) {
        return 0;
    }
    for (i = 0; i < p->keymap_count; i++) {
        if (p->keymap[i].button == EIDOS_PAD_SPEECH) {
            return 0;
        }
    }
    for (i = 0; i < p->padmap_count; i++) {
        if (p->padmap[i].button == EIDOS_PAD_SPEECH
            || (is_left_trigger(&p->padmap[i]) && p->padmap[i].button != EIDOS_PAD_L)) {
            return 0;
        }
    }
    for (k = 0; k < MAX_PADS; k++) {
        pads += p->pads[k] != NULL;
        with += p->pads[k] != NULL && SDL_GamepadHasAxis(p->pads[k], SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    }
    return pads == 0 || with > 0;
}

/* Rebuilt from the whole table on every pump, as the keyboard is.         */
static u32 read_pads(const EidosPlatform *p)
{
    static const EidosPadBinding trigger = { EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, EIDOS_PAD_SPEECH };
    const int speech = eidos_platform_speech_trigger(p);
    u32 word = 0;
    u32 i;
    int k;

    for (k = 0; k < MAX_PADS; k++) {
        int type;

        if (p->pads[k] == NULL) {
            continue;
        }
        type = (int)SDL_GetGamepadTypeForID(pad_id(p->pads[k]));
        if (speech && pad_binding_held(p->pads[k], &trigger)) {
            word |= trigger.button;
        }
        for (i = 0; i < p->padmap_count; i++) {
            EidosPadBinding b = pad_binding_for(p, &p->padmap[i], type);

            if (speech && is_left_trigger(&b)) {
                continue;               /* the speech's now, not L */
            }
            if (pad_binding_held(p->pads[k], &b)) {
                word |= p->padmap[i].button;
            }
        }
    }
    return word;
}

/* The buttons of one pad control, for its press (pad_tapped). */
static u32 pad_buttons(const EidosPlatform *p, SDL_JoystickID id, int kind, int index)
{
    const int type = (int)SDL_GetGamepadTypeForID(id);
    u32 word = 0;
    u32 i;

    if (kind == EIDOS_PADBIND_AXIS_POS && index == SDL_GAMEPAD_AXIS_LEFT_TRIGGER && eidos_platform_speech_trigger(p)) {
        return EIDOS_PAD_SPEECH;    /* the speech's now, not L (read_pads) */
    }
    for (i = 0; i < p->padmap_count; i++) {
        const EidosPadBinding b = pad_binding_for(p, &p->padmap[i], type);

        if (b.kind == kind && b.index == index) {
            word |= p->padmap[i].button;
        }
    }
    return word;
}

/* The right stick is not the game's.  For the speech (engine/access/pad.c) it is out one way at a time, and that way
 * until it comes back: one flick, one press. */
#define FLICK_OUT  20000
#define FLICK_BACK 10000

static int right_stick_way(SDL_Gamepad *gc, int was)
{
    const int x = SDL_GetGamepadAxis(gc, SDL_GAMEPAD_AXIS_RIGHTX), y = SDL_GetGamepadAxis(gc, SDL_GAMEPAD_AXIS_RIGHTY);
    const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, far = ax > ay ? ax : ay;

    if (was != 0) {
        return far > FLICK_BACK ? was : 0;
    }
    if (far < FLICK_OUT) {
        return 0;
    }
    return ax > ay ? 1 << (2 * SDL_GAMEPAD_AXIS_RIGHTX + (x < 0)) : 1 << (2 * SDL_GAMEPAD_AXIS_RIGHTY + (y < 0));
}

/* With speech on (the caller asks): the pads' own controls, whatever they are bound to (BwInputState.pad_ctl). */
static void read_controls(EidosPlatform *p, u32 ctl[2])
{
    int k, i;

    for (k = 0; k < MAX_PADS; k++) {
        if (p->pads[k] == NULL) {
            p->rs_way[k] = 0;
            continue;
        }
        for (i = 0; i < SDL_GAMEPAD_BUTTON_COUNT && i < 32; i++) {
            ctl[0] |= SDL_GetGamepadButton(p->pads[k], (SDL_GamepadButton)i) ? 1u << i : 0u;
        }
        for (i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++) {
            const int v = i == SDL_GAMEPAD_AXIS_RIGHTX || i == SDL_GAMEPAD_AXIS_RIGHTY
                          ? 0 : SDL_GetGamepadAxis(p->pads[k], (SDL_GamepadAxis)i);

            ctl[1] |= v >= PAD_AXIS_THRESHOLD ? 1u << (2 * i) : v <= -PAD_AXIS_THRESHOLD ? 2u << (2 * i) : 0u;
        }
        i = right_stick_way(p->pads[k], p->rs_way[k]);
        if (i != 0 && p->rs_way[k] == 0) {
            p->pad_last = 1;            /* its names in the hints, as after a button */
            p->touch_last = 0;
            p->pad_type = (int)SDL_GetGamepadTypeForID(pad_id(p->pads[k]));
        }
        p->rs_way[k] = i;
        ctl[1] |= (u32)i;
    }
}

/* ------------------------------------------------------------------ */
/* The stylus                                                          */
/* ------------------------------------------------------------------ */

static void place(const EidosPlatform *p, EidosScreenPlacement *pl)
{
    eidos_layout_place(p->layout, p->swap, p->gap, pl);
}

/* Where the screens land in an output of w x h, at the pixel scale set.  In
 * the one-screen layout this is the fallback's (the two screens side by
 * side): the world view has no screen rectangles of its own. */
static void viewport(const EidosPlatform *p, const EidosScreenPlacement *pl,
                     int w, int h, EidosViewport *vp)
{
    if (p->layout == EIDOS_LAYOUT_ONE) {
        eidos_one_fallback_viewport(p->swap, p->pixel_scale, w, h, vp);
        return;
    }
    eidos_display_viewport_n(pl, w, h, p->pixel_scale, vp);
}

/* The window size for the arrangement when there is no saved one. */
static void default_window_size(const EidosPlatform *p, int *w, int *h)
{
    EidosScreenPlacement pl;
    SDL_Rect area;
    SDL_DisplayID idx = p->window != NULL ? SDL_GetDisplayForWindow(p->window)
                                          : SDL_GetPrimaryDisplay();

    place(p, &pl);
    if (idx == 0 || !SDL_GetDisplayUsableBounds(idx, &area)) {
        area.w = area.h = 0;
    }
    eidos_first_window_size(&pl, area.w, area.h, EIDOS_FIRST_WINDOW_PERCENT, w, h);
}

static void out_size(const EidosPlatform *p, int *w, int *h)
{
    *w = *h = 0;
    if (p->gl != NULL) {
        SDL_GetWindowSizeInPixels(p->window, w, h);
    } else if (p->renderer == NULL ||
               !SDL_GetCurrentRenderOutputSize(p->renderer, w, h)) {
        if (p->window != NULL) {
            SDL_GetWindowSize(p->window, w, h);
        }
    }
}

/* The most rows the world's 3D is drawn with (0: the window's own).  A
 * phone's screen has far more rows than a DS scene needs, and filling
 * them all costs most of a frame there: the phone hosts (EIDOS_GL_ES) draw
 * the 3D at 720 rows and the world stretches it.  EIDOS_3D_ROWS sets it
 * anywhere (0: off). */
static int rows_3d(void)
{
    static int rows = -1;

    if (rows < 0) {
        const char *v = getenv("EIDOS_3D_ROWS");

        rows = v != NULL ? atoi(v) : getenv("EIDOS_GL_ES") != NULL ? 720 : 0;
        if (rows < 0 || (rows > 0 && rows < 192)) {
            rows = 192;
        }
    }
    return rows;
}

/* rows_3d for one frame.  A battle on the real map draws the map around it
 * too, and costs a console's GPU far more than the field: EIDOS_BACKDROP_ROWS
 * is the most rows there (0 or not set: as any other scene). */
static int rows_3d_for(const struct G3dSnapshot *snap)
{
    static int backdrop = -1;
    const int rows = rows_3d();

    if (backdrop < 0) {
        const char *v = getenv("EIDOS_BACKDROP_ROWS");

        backdrop = v != NULL ? atoi(v) : 0;
        if (backdrop < 0 || (backdrop > 0 && backdrop < 192)) {
            backdrop = 192;
        }
    }
    if (backdrop == 0 || snap == NULL || !snap->backdrop.valid) {
        return rows;
    }
    return rows == 0 || backdrop < rows ? backdrop : rows;
}

/* The screen the world shows: the interface's choice, or the screen the
 * frame's 3D is on (EidosUiView.follow_3d). */
static int world_screen(const EidosPlatform *p)
{
    return p->ui_view.follow_3d ? p->screen3d & 1 : p->ui_view.world_screen;
}

/* The world's part of the window: all of it, less the strip a phone's
 * hint bar keeps at the bottom (EidosUiView.bottom). */
/* The box the interface asked the world to be drawn in
 * (EidosUiView.box_*), when it is a real rectangle of the window. */
static int world_box(const EidosPlatform *p, SDL_Rect *box)
{
    const EidosUiView *v = &p->ui_view;
    int ow, oh;

    out_size(p, &ow, &oh);
    if (p->layout != EIDOS_LAYOUT_ONE || v->box_w <= 0 || v->box_h <= 0 || v->box_x + v->box_w <= 0 || v->box_y + v->box_h <= 0
        || v->box_x >= ow || v->box_y >= oh
        || (v->down == 0 && v->box_y + v->box_h > oh)) {     /* (it may go on past every side: EidosUiView.side, down, ui_page_world_foot, ui_page_world_right) */
        return 0;
    }
    box->x = v->box_x;
    box->y = v->box_y;
    box->w = v->box_w;
    box->h = v->box_h;
    return 1;
}

static void world_size(const EidosPlatform *p, int *w, int *h)
{
    int b = p->ui_view.bottom;
    SDL_Rect box;

    if (world_box(p, &box)) {
        *w = box.w;
        *h = box.h;
        return;
    }
    out_size(p, w, h);
    if (p->layout == EIDOS_LAYOUT_ONE && b > 0 && b < *h / 2) {
        *h -= b;
    }
}

void eidos_platform_viewport(const EidosPlatform *p, EidosViewport *vp)
{
    EidosScreenPlacement pl;
    int w, h;

    place(p, &pl);
    out_size(p, &w, &h);
    viewport(p, &pl, w, h, vp);
}

int eidos_platform_window_to_touch(const EidosPlatform *p, int win_w,
                                   int win_h, int wx, int wy, int *x, int *y)
{
    EidosScreenPlacement pl;
    EidosViewport vp;

    if (p == NULL || win_w <= 0 || win_h <= 0) {
        return 0;
    }
    place(p, &pl);
    viewport(p, &pl, win_w, win_h, &vp);
    return eidos_viewport_to_touch(&pl, &vp, wx, wy, x, y);
}

/*
 * The world view is on: the one-screen layout, a view that asks for the
 * world, and a presenter that can draw it (the GPU one, with the GPU 3D).
 * Otherwise the one-screen layout shows the fallback.
 */
#ifdef EIDOS_PS4
extern int bw_battle_view_at_work(void) __attribute__((weak));   /* sdk/battle_view.c */
#endif
extern int bw_battle_view_active(void) __attribute__((weak));    /* sdk/battle_view.c, eidos_boot only */

static int world_active(const EidosPlatform *p)
{
    return p != NULL && p->layout == EIDOS_LAYOUT_ONE && p->gl != NULL &&
           eidos_gpu_has3d(p->gl) && p->ui_view.mode == EIDOS_VIEW_WORLD;
}

/* ------------------------------------------------------------------ */
/* The phone's on-screen controller                                    */
/* ------------------------------------------------------------------ */

#define TOUCH_TAP_PUMPS 4u

/* The control under (x, y) in output pixels, -1 none: of the controls whose
 * box holds it, the one whose middle is nearest (the boxes reach a little
 * past what is drawn, and touch each other between A B X Y). */
static int touch_control_at(const EidosPlatform *p, int x, int y)
{
    int i, best = -1;
    long long bd = 0;

    for (i = 0; i < p->tc_n; i++) {
        const EidosTouchControl *t = &p->tc[i];

        if (x >= t->x && y >= t->y && x < t->x + t->w && y < t->y + t->h) {
            long long dx = (long long)(x - (t->x + t->w / 2)), dy = (long long)(y - (t->y + t->h / 2));
            long long d = dx * dx + dy * dy;

            if (best < 0 || d < bd) {
                best = i;
                bd = d;
            }
        }
    }
    return best;
}

/* The stick's keys for a finger at (x, y): the direction from its middle
 * as the D-pad's, eight ways (a diagonal holds two keys), nothing near the
 * middle.  The finger keeps the stick when it slides off it. */
static u32 touch_dpad_keys(const EidosTouchControl *t, int x, int y)
{
    const int dx = x - (t->x + t->w / 2), dy = y - (t->y + t->h / 2), dead = t->w / 12;
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    u32 k = 0;

    /* within 30 degrees of an axis that axis alone (a menu's cursor goes
     * the one way meant): tan(30) ~ 0.577 */
    if (ax > dead && ax * 1000 > ay * 577) {
        k |= dx < 0 ? BW_KEY_LEFT : BW_KEY_RIGHT;
    }
    if (ay > dead && ay * 1000 > ax * 577) {
        k |= dy < 0 ? BW_KEY_UP : BW_KEY_DOWN;
    }
    return k;
}

static u32 touch_keys_at(const EidosPlatform *p, int ctl, int x, int y)
{
    if (ctl < 0 || ctl >= p->tc_n) {
        return 0;
    }
    if (p->tc[ctl].dpad) {
        return touch_dpad_keys(&p->tc[ctl], x, y);
    }
    /* a button finger may slide onto the next button (A to B) */
    ctl = touch_control_at(p, x, y);
    return ctl >= 0 && !p->tc[ctl].dpad ? p->tc[ctl].keys : 0;
}

static void touch_finger_xy(const EidosPlatform *p, float nx, float ny, int *x, int *y)
{
    int ow = 0, oh = 0;

    out_size(p, &ow, &oh);
    *x = (int)(nx * (float)ow);
    *y = (int)(ny * (float)oh);
}

static EidosPlatform *g_plat_touch;
static u32 g_world_asked;           /* pumps left in which a finger may walk: a scene with the stick asks every frame */
#define WORLD_ASK_PUMPS 60u

/* Every finger off the controller is let go (the window went to the background: the system may not say that they
 * lifted, and a finger kept would walk on). */
static void touch_free_drop(EidosPlatform *p)
{
    p->world_f.on = 0;
    if (p->ui_f.on) {
        p->ui_f.on = 0;
        p->ui_f.released = 1;
    }
}

int eidos_platform_touch_world_stick(int *ax, int *ay, int *cx, int *cy)
{
    const EidosPlatform *p = g_plat_touch;

    g_world_asked = WORLD_ASK_PUMPS;
    if (p == NULL || !p->world_f.on) {
        return 0;
    }
    if (ax != NULL) *ax = p->world_f.ax;
    if (ay != NULL) *ay = p->world_f.ay;
    if (cx != NULL) *cx = p->world_f.x;
    if (cy != NULL) *cy = p->world_f.y;
    return 1;
}

static void event_push(SDL_Event *e);

static EidosPlatform *g_plat_script;    /* the window the interface is drawn in */
/* the mouse SDL makes of a touch's first finger, as the scripted finger's (SDL makes it below the event queue) */
static struct { int on, id, x, y; } g_script_mouse;

void eidos_platform_test_finger(int id, int kind, int x, int y)
{
    SDL_Event e;
    int ow = 0, oh = 0;

    if (g_plat_script == NULL) {
        return;
    }
    out_size(g_plat_script, &ow, &oh);
    if (ow <= 0 || oh <= 0) {
        return;
    }
    if (kind == 0 && g_script_mouse.on != 1) {
        g_script_mouse.on = 1;
        g_script_mouse.id = id;
    }
    if (g_script_mouse.on == 1 && g_script_mouse.id == id) {
        g_script_mouse.x = x;
        g_script_mouse.y = y;
        if (kind != 1) {
            SDL_zero(e);
            e.type = kind == 0 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.which = SDL_TOUCH_MOUSEID;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = (float)x;
            e.button.y = (float)y;
            event_push(&e);
        }
        if (kind == 2) {
            g_script_mouse.on = 3;      /* down until its release is read; the mouse stays where the finger left */
        }
    }
    SDL_zero(e);
    e.type = kind == 0 ? SDL_EVENT_FINGER_DOWN : kind == 1 ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_UP;
    e.tfinger.fingerID = (SDL_FingerID)(id + 1);
    e.tfinger.x = ((float)x + 0.5f) / (float)ow;
    e.tfinger.y = ((float)y + 0.5f) / (float)oh;
    event_push(&e);
}

#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
#include "test_pad.h"
#endif

/* The `pad` steps of a script: a gamepad SDL makes up, whose presses are SDL's own events (test_pad.h). */
int eidos_platform_test_pad(const char *step)
{
#if defined(__wasm__)
    return bw_host_test_pad(step);
#elif defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
    return test_pad_step(step);
#else
    (void)step;
    return -1;
#endif
}

/* A finger went down, moved or lifted (SDL_EVENT_FINGER_*). */
static void touch_finger(EidosPlatform *p, const SDL_TouchFingerEvent *f, int kind)
{
    int i, slot = -1, x, y, ow = 0, oh = 0;

    g_plat_touch = p;
    out_size(p, &ow, &oh);
    touch_finger_xy(p, f->x, f->y, &x, &y);

    /* a finger already followed, off the controller */
    if (p->ui_f.on && p->ui_f.id == f->fingerID) {
        p->ui_f.x = x;
        p->ui_f.y = y;
        if (kind == 2) {
            p->ui_f.on = 0;
            p->ui_f.released = 1;
        }
        return;
    }
    if (p->world_f.on && p->world_f.id == f->fingerID) {
        p->world_f.x = x;
        p->world_f.y = y;
        if (kind == 2) {
            p->world_f.on = 0;
        }
        return;
    }

    for (i = 0; i < EIDOS_TOUCH_FINGERS; i++) {
        if (p->finger[i].on && p->finger[i].id == f->fingerID) {
            slot = i;
            break;
        }
    }
    if (kind == 0) {
        int ctl = touch_control_at(p, x, y);

        if (ctl < 0) {
            /* off the controller: it walks, or it is the pointer beside the finger that walks or holds a control */
            int any_ctl_down = p->m_swallow;

            for (i = 0; i < EIDOS_TOUCH_FINGERS && !any_ctl_down; i++) {
                if (p->finger[i].on == 1) {
                    any_ctl_down = 1;
                }
            }
            p->pad_last = 0;
            p->touch_last = 1;
            if (g_world_asked != 0 && !p->world_f.on && ow > 0 && x < ow / 2 && !any_ctl_down && !p->ui_f.on) {
                p->world_f.on = 1;
                p->world_f.id = f->fingerID;
                p->world_f.ax = x;
                p->world_f.ay = y;
                p->world_f.x = x;
                p->world_f.y = y;
            } else if ((p->world_f.on || any_ctl_down) && !p->ui_f.on) {
                p->ui_f.on = 1;
                p->ui_f.id = f->fingerID;
                p->ui_f.x = x;
                p->ui_f.y = y;
                p->ui_f.pressed = 1;
            }
            return;
        }
        if (slot < 0) {
            for (i = 0; i < EIDOS_TOUCH_FINGERS && slot < 0; i++) {
                if (!p->finger[i].on) {
                    slot = i;
                }
            }
            if (slot < 0) {
                return;
            }
        }
        p->finger[slot].on = 1;
        p->finger[slot].id = f->fingerID;
        p->finger[slot].ctl = ctl;
        p->finger[slot].keys = touch_keys_at(p, ctl, x, y);
        p->finger[slot].down_at = p->touch_pump;
        p->finger[slot].x = x;
        p->finger[slot].y = y;
        p->pad_last = 0;
        p->touch_last = 1;
    } else if (slot >= 0 && kind == 1 && p->finger[slot].on == 1) {
        p->finger[slot].keys = touch_keys_at(p, p->finger[slot].ctl, x, y);
        p->finger[slot].x = x;
        p->finger[slot].y = y;
    } else if (slot >= 0 && kind == 2) {
        /* a quick tap still holds its button a few frames, or the game,
         * which reads the buttons once a frame, may never see it */
        p->finger[slot].on = p->touch_pump - p->finger[slot].down_at < TOUCH_TAP_PUMPS ? 2 : 0;
        if (p->finger[slot].on == 0) {
            p->finger[slot].keys = 0;
        }
    }
}

/* A touch-made press of the mouse at (x, y) in window units: on a control
 * it is the controller's, not the interface's. */
static int touch_press_on_control(const EidosPlatform *p, float wx, float wy)
{
    int ww = 0, wh = 0, ow = 0, oh = 0;

    if (p->tc_n == 0 || p->window == NULL) {
        return 0;
    }
    SDL_GetWindowSize(p->window, &ww, &wh);
    out_size(p, &ow, &oh);
    if (ww <= 0 || wh <= 0) {
        return 0;
    }
    return touch_control_at(p, (int)(wx * (float)ow / (float)ww), (int)(wy * (float)oh / (float)wh)) >= 0;
}

void eidos_platform_set_touch_controls(EidosPlatform *p, const EidosTouchControl *c, int n)
{
    int i;

    if (p == NULL) {
        return;
    }
    g_plat_script = p;
    if (n > EIDOS_TOUCH_CONTROLS_MAX) {
        n = EIDOS_TOUCH_CONTROLS_MAX;
    }
    if (n != p->tc_n) {
        /* the controller came or went: no finger keeps a control */
        for (i = 0; i < EIDOS_TOUCH_FINGERS; i++) {
            p->finger[i].on = 0;
            p->finger[i].keys = 0;
        }
    }
    for (i = 0; i < n; i++) {
        p->tc[i] = c[i];
    }
    p->tc_n = n;
}

u32 eidos_platform_touch_keys(const EidosPlatform *p)
{
    return p != NULL ? p->touch_keys : 0;
}

int eidos_platform_touch_stick(const EidosPlatform *p, int *dx, int *dy)
{
    int i;

    *dx = *dy = 0;
    if (p == NULL) {
        return 0;
    }
    for (i = 0; i < EIDOS_TOUCH_FINGERS; i++) {
        const int c = p->finger[i].ctl;

        if (p->finger[i].on == 1 && c >= 0 && c < p->tc_n && p->tc[c].dpad) {
            *dx = p->finger[i].x - (p->tc[c].x + p->tc[c].w / 2);
            *dy = p->finger[i].y - (p->tc[c].y + p->tc[c].h / 2);
            return 1;
        }
    }
    return 0;
}

static void read_stylus(EidosPlatform *p)
{
    float fx = 0.0f, fy = 0.0f;
    SDL_MouseButtonFlags buttons = eidos_embed_on() ? (SDL_MouseButtonFlags)eidos_embed_mouse(&fx, &fy)
                                                    : SDL_GetMouseState(&fx, &fy);
    int mx = (int)fx, my = (int)fy, ww = 0, wh = 0, x = 0, y = 0, inside;

    if (!(buttons & SDL_BUTTON_MASK(SDL_BUTTON_LEFT)) || p->window == NULL ||
        world_active(p) || p->m_swallow) {
        /* In the world view the mouse belongs to the interface layer
         * (eidos_platform_mouse); the stylus is only the fallback's. */
        p->touch_down = 0;
        return;
    }
    SDL_GetWindowSize(p->window, &ww, &wh);
    {
        /* The mouse is in window units, the picture in output pixels. */
        int ow = 0, oh = 0;
        out_size(p, &ow, &oh);
        if (ww > 0 && wh > 0 && ow > 0 && oh > 0) {
            mx = (int)((s64)mx * ow / ww);
            my = (int)((s64)my * oh / wh);
            ww = ow;
            wh = oh;
        }
    }
    inside = eidos_platform_window_to_touch(p, ww, wh, mx, my, &x, &y);
    if (!p->touch_down && !inside) {
        return;                         /* a press off the panel            */
    }
    p->touch_down = 1;
    p->touch_x = x;
    p->touch_y = y;
}

int eidos_platform_touch(const EidosPlatform *p, int *x, int *y)
{
    if (p == NULL || !p->touch_down) {
        return 0;
    }
    if (x != NULL) {
        *x = p->touch_x;
    }
    if (y != NULL) {
        *y = p->touch_y;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Timing                                                              */
/* ------------------------------------------------------------------ */

u64 eidos_frame_period_ns(void)
{
    return (u64)EIDOS_DS_FRAME_CLOCKS * 1000000000ull
           / (u64)EIDOS_DS_SYSTEM_CLOCK;
}

/*
 * Nanoseconds since perf_start, without the overflow a plain
 * `elapsed * 1000000000 / freq` has: the product overflows 64 bits after
 * about half an hour on a 10 MHz performance counter, which is exactly the
 * kind of bug that only shows up in a long session.
 */
static u64 now_ns(const EidosPlatform *p)
{
    u64 elapsed = SDL_GetPerformanceCounter() - p->perf_start;
    u64 whole = elapsed / p->perf_freq;
    u64 frac = elapsed % p->perf_freq;
    return whole * 1000000000ull + frac * 1000000000ull / p->perf_freq;
}

u64 eidos_platform_now_ns(const EidosPlatform *p)
{
    return p == NULL ? 0 : now_ns(p);
}

u32 eidos_platform_lag_frames(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->lag_frames;
}

u32 eidos_platform_late_frames(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->late_frames;
}

static int g_fast_forward_locked;
static int g_fast_touch_on;

static int g_fast_tapped;           /* the interface's button was tapped since the last pump */

void eidos_platform_fast_forward_lock(int locked)
{
    g_fast_forward_locked = locked != 0;
    if (g_fast_forward_locked) {
        g_fast_touch_on = 0;
        g_fast_tapped = 0;
    }
}

int eidos_platform_fast_forward_locked(void)
{
    return g_fast_forward_locked;
}

void eidos_platform_fast_touch_toggle(void)
{
    g_fast_tapped = !g_fast_forward_locked;
}

/* Fast forward's control counts only when this window holds the keyboard and the key is not part of a desktop
 * shortcut (Alt+Tab, Ctrl+Tab, Super+Tab with the default key). */
static int fast_keys_free(const EidosPlatform *p)
{
    const bool *keys = SDL_GetKeyboardState(NULL);

    if (p->window == NULL || (SDL_GetWindowFlags(p->window) & SDL_WINDOW_INPUT_FOCUS) == 0) {
        return 0;
    }
    return keys == NULL || !(keys[SDL_SCANCODE_LALT] || keys[SDL_SCANCODE_RALT] || keys[SDL_SCANCODE_LCTRL]
                             || keys[SDL_SCANCODE_RCTRL] || keys[SDL_SCANCODE_LGUI] || keys[SDL_SCANCODE_RGUI]);
}

int eidos_platform_fast_held(u32 keyboard, u32 pads)
{
    return ((keyboard | pads) & EIDOS_PAD_FAST) != 0;
}

int eidos_platform_fast_step(int on, int held, int was_held, int toggle, int locked)
{
    if (locked) {
        return 0;       /* (a toggled one ends: it does not start again by itself when the session closes) */
    }
    if (!toggle) {
        return held != 0;
    }
    return held && !was_held ? !on : on != 0;
}

static int g_fast_hidden;        /* the interface covers the game: as fast as the host can */

void eidos_platform_fast_hidden(int hidden)
{
    g_fast_hidden = hidden != 0;
}

static int g_fast_forced;        /* the last answer was the program's own jump */
static int g_fast_sync;          /* 1x for a moment whose sound must fit the picture */

void eidos_platform_fast_sync(int hold)
{
    g_fast_sync = hold != 0;
}

int eidos_platform_fast_forced(void)
{
    return g_fast_forced;
}

int eidos_platform_fast_forward(const EidosPlatform *p)
{
    const bool *keys;

    g_fast_forced = 0;
    if (p == NULL || p->window == NULL) {
        return 0;
    }
    if (g_fast_forward_locked) {
        return 1;
    }
    if (g_fast_hidden) {
        g_fast_forced = 1;
        return EIDOS_FAST_FORWARD_MAX;
    }
    /* On (eidos_platform_pump: its control held, or toggled): the setting's speed; on the keyboard F held is at
     * least four times and left Shift as fast as the host can, as they were with Tab before the control could be
     * bound. */
#ifdef EIDOS_PS4
    /* (a battle's map is being made, from the encounter on: faster, its opening would stand still and wait for it) */
    if ((p->fast_on || g_fast_touch_on) && bw_battle_view_at_work != NULL && bw_battle_view_at_work()) {
        return 1;
    }
#endif
    if (p->fast_on || g_fast_touch_on) {
        const int speed = eidos_settings_get(EIDOS_OPT_FAST_SPEED);
        int f = speed == 3 ? EIDOS_FAST_FORWARD_MAX : speed == 2 ? EIDOS_FAST_FORWARD_X4
              : speed == 1 ? EIDOS_FAST_FORWARD_X3 : EIDOS_FAST_FORWARD;

        if (g_fast_sync) {
            return 1;
        }
        keys = SDL_GetKeyboardState(NULL);
        if (keys != NULL && (SDL_GetWindowFlags(p->window) & SDL_WINDOW_INPUT_FOCUS)) {
            if (keys[SDL_SCANCODE_LSHIFT]) {
                f = EIDOS_FAST_FORWARD_MAX;
            } else if (keys[SDL_SCANCODE_F] && f < EIDOS_FAST_FORWARD_X4) {
                f = EIDOS_FAST_FORWARD_X4;
            }
        }
        return f;
    }
    /* EIDOS_FAST_UNTIL_BATTLE (the spot editor's Preview in game): as fast
     * as possible until the first battle shows, then the normal speed; =start
     * (its Play battle) only until EIDOS_DEBUG_BATTLE starts the battle, so
     * the encounter's own transition plays at its speed. */
    {
        static int until = -1, seen;

        if (until < 0) {
            const char *v = getenv("EIDOS_FAST_UNTIL_BATTLE");

            until = v == NULL || *v == '\0' ? 0 : strcmp(v, "start") == 0 ? 2 : 1;
        }
        if (until && !seen) {
            if (until == 2 ? (eidos_ui_debug_battle_started != NULL && eidos_ui_debug_battle_started())
                           : (bw_battle_view_active != NULL && bw_battle_view_active())) {
                seen = 1;
            } else {
                g_fast_forced = 1;
                return EIDOS_FAST_FORWARD_MAX;
            }
        }
    }
    /* EIDOS_FAST_FORWARD=1 holds Tab down for a whole run, =3 at three
     * times, =4 Tab and F, =max left Shift and Tab (tests, timing). */
    {
        static int env = -1;

        if (env < 0) {
            const char *v = getenv("EIDOS_FAST_FORWARD");
            env = (v == NULL || *v == '\0' || strcmp(v, "0") == 0) ? 1
                : strcmp(v, "max") == 0 ? EIDOS_FAST_FORWARD_MAX
                : strcmp(v, "4") == 0 ? EIDOS_FAST_FORWARD_X4
                : strcmp(v, "3") == 0 ? EIDOS_FAST_FORWARD_X3
                : EIDOS_FAST_FORWARD;
        }
        return env > 1 && g_fast_sync ? 1 : env;
    }
}

/* A sleep of the frame thread.  In the wasm32 build the program's threads
 * take turns on one host thread (sdk/plat_thread.h): the others run while
 * this one waits. */
static void eidos_delay_ms(Uint32 ms)
{
#if defined(__wasm__)
    bw_thread_sleep_ns(ms > 0 ? (unsigned long long)ms * 1000000ull : 100000ull);
#else
    SDL_Delay(ms);
#endif
}

/* The VSync setting.  On a display at 60 Hz or a whole multiple of it
 * (59.94 counts: 57 to 63 Hz per 60), the game runs at the display's own
 * rate instead of the DS's 59.83 Hz, and the backend waits for the vblank
 * with one frame queued: every frame is shown for the same time.  On other
 * rates (50, 75, 144 Hz) and in fast forward the clock alone paces, as
 * without the setting.  Audio needs no change: the mixer makes what the
 * device asks for, so 0.3% more frames only means 0.3% faster music. */
static void pacer_vsync(EidosPlatform *p, int ff)
{
    int want;

    if (p->refresh_hz == 0.0f) {   /* -1: the rate is not known */
        const SDL_DisplayMode *m = p->window != NULL
            ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(p->window)) : NULL;
        int k = 0;

        const char *force = getenv("EIDOS_REFRESH_HZ");   /* tests: as if the display ran at this rate */

        p->refresh_hz = m != NULL && m->refresh_rate > 0.0f ? m->refresh_rate : -1.0f;
        if (force != NULL && atof(force) > 0.0) {
            p->refresh_hz = (float)atof(force);
        }
        if (p->refresh_hz > 0.0f) {
            k = (int)(p->refresh_hz / 60.0f + 0.5f);
            if (k < 1 || p->refresh_hz < 57.0f * (float)k || p->refresh_hz > 63.0f * (float)k) {
                k = 0;
            }
        }
        p->vsync_k = k;
        p->vsync_on = -1;   /* tell the backend again, whatever it was */
        {
            char hz[16];

            snprintf(hz, sizeof hz, "%.2f", p->refresh_hz);
            eidos_bench_note("refresh_hz", hz);
        }
    }
    /* (off while the player's fast forward is on, in its 1x moments too: the swapchain is not made again for each) */
    want = p->gl != NULL && ff == 1 && (g_fast_forward_locked || !(p->fast_on || g_fast_touch_on))
           && (p->vsync_k > 0 || p->vsync_free)
           && eidos_settings_get(EIDOS_OPT_VSYNC) != 0;
    if (want != p->vsync_on) {
        p->vsync_on = want;
        if (p->gl != NULL) {
            eidos_gpu_set_vsync(p->gl, want);
        }
        if (ff == 1) {
            eidos_bench_note("vsync", want ? "on" : "off");   /* the run's last pacing */
        }
        p->paced = 0;   /* a new period: the schedule restarts from now */
    }
}

static int pace_off(void)
{
    /* EIDOS_NOWAIT=1: no pacing at all, every frame drawn and shown,
     * so a run's wall time is what its frames cost (a benchmark). */
    static int nowait = -1;

    if (nowait < 0) {
        const char *v = getenv("EIDOS_NOWAIT");

        nowait = v != NULL && *v != '\0' && strcmp(v, "0") != 0;
    }
    return nowait;
}

/* The schedule goes on by one frame: when the next one is due.  0: now. */
static u64 pace_next(EidosPlatform *p)
{
    u64 now;
    u64 period;
    u64 step;
    u64 rem_step;
    int ff;

    /* Fast forward: the period is the factor times shorter (with
     * EIDOS_FAST_FORWARD_MAX the host is always behind, so it never waits). */
    ff = eidos_platform_fast_forward(p);
    pacer_vsync(p, ff);
    if (p->vsync_on && p->vsync_k > 0) {
        /* k vblanks a frame; the present's own wait keeps the phase, the
         * clock only stops a 120 Hz display from showing 120 frames.  The
         * clock runs 0.5% short so the vblank, never the clock, is the
         * last wait: a clock a little slow would skip a vblank now and
         * then, the very stutter VSync is for. */
        period = (u64)((double)p->vsync_k * 1e9 * 0.995 / (double)p->refresh_hz
                       * (double)EIDOS_DS_SYSTEM_CLOCK);
    } else {
        period = (u64)EIDOS_DS_FRAME_CLOCKS * 1000000000ull / (u64)ff;
    }
    step = period / (u64)EIDOS_DS_SYSTEM_CLOCK;
    /* 560190 * 10^9 mod 33513982 = 3790034, the part of the period the
     * integer nanosecond count drops.  Accumulating it adds the missing
     * nanosecond back every ninth frame instead of losing 0.113 ns a frame. */
    rem_step = period % (u64)EIDOS_DS_SYSTEM_CLOCK;
    now = now_ns(p);
    if (!p->paced) {
        p->next_ns = now;
        p->period_rem = 0;
        p->paced = 1;
    }

    p->next_ns += step;
    p->period_rem += rem_step;
    if (p->period_rem >= (u64)EIDOS_DS_SYSTEM_CLOCK) {
        p->period_rem -= (u64)EIDOS_DS_SYSTEM_CLOCK;
        p->next_ns += 1;
    }

#if defined(EIDOS_PS4) || defined(__wasm__)
    /* The threads take turns (sdk/plat_thread.c), and only a wait here gives the others theirs.  A pace that never
     * waits starves them: at full fast forward, and with VSync on at any speed, where the present is the wait.  A game
     * started again (the game's own reset, the title after the ending, "back to the title", the style chooser's
     * preview) runs on a new thread, and without this its screen stays black. */
    bw_thread_sleep_ns(1u);
#endif
#ifdef EIDOS_PS4
    /* The vblank is the last wait, and the clock above runs 0.5% short of it: the schedule would fall behind by that
     * much a frame, and a frame be dropped every two or three seconds to catch up.  So it follows the vblank, by at
     * most 1% of a frame; a frame that is truly late still counts. */
    if (p->vsync_on && now > p->next_ns) {
        p->next_ns += now - p->next_ns < step / 100u ? now - p->next_ns : step / 100u;
    }
#endif
    p->lag_frames = now > p->next_ns ? (u32)((now - p->next_ns) / step) : 0;
    if (now > p->next_ns + 4 * step) {
        /* More than four frames behind: a breakpoint, a suspended machine or
         * a host that cannot keep up.  Running the backlog would show a
         * burst of fast frames, so the schedule is restarted from now. */
        p->late_frames++;
        p->next_ns = now;
        p->period_rem = 0;
        return 0;
    }
    return p->next_ns;
}

void eidos_platform_wait_frame(EidosPlatform *p)
{
    if (p != NULL && !pace_off()) {
        eidos_platform_wait_until(p, pace_next(p));
    }
}

u64 eidos_platform_plan_frame(EidosPlatform *p, u64 frame)
{
    if (p == NULL || pace_off()) {
        /* a run with no waits has the game's own clock */
        return (u64)((double)frame * 1e9 * (double)EIDOS_DS_FRAME_CLOCKS / (double)EIDOS_DS_SYSTEM_CLOCK);
    }
    (void)pace_next(p);
    return p->next_ns;
}

/* The refresh rate of the window's display, 0 when it is not known. */
double eidos_platform_refresh_hz(EidosPlatform *p)
{
    if (p == NULL) {
        return 0.0;
    }
    if (p->refresh_hz == 0.0f) {
        pacer_vsync(p, eidos_platform_fast_forward(p));
    }
    return p->refresh_hz > 0.0f ? (double)p->refresh_hz : 0.0;
}

/* The pictures follow the display's refreshes though its rate is no multiple
 * of the tick: true when the backend waits for them. */
int eidos_platform_follow_refresh(EidosPlatform *p, int on)
{
    p->vsync_free = on;
    return on && p->vsync_on == 1;
}

int eidos_platform_paced(EidosPlatform *p)
{
    return p != NULL && !pace_off();
}

void eidos_platform_wait_until(EidosPlatform *p, u64 until)
{
    if (p == NULL || pace_off()) {
        return;
    }
    for (;;) {
        u64 now = now_ns(p);
        u64 left;

        if (now >= until) {
            return;
        }
        left = until - now;
        if (left > 2500000ull) {
            /* Sleep the bulk, but leave about 2 ms: SDL_Delay may overshoot
             * by the host scheduler's resolution (1 ms at best). */
            eidos_delay_ms((Uint32)((left - 2000000ull) / 1000000ull));
        } else {
            /* The last stretch: yield the core instead of burning it. */
            eidos_delay_ms(0);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

/* The master volume: a gain on the final mixed sample, saturating (a gain
 * over 100 percent is allowed for a later boost option). */
s16 eidos_audio_gain(s16 v, int percent)
{
    int r = ((int)v * percent + (v < 0 ? -50 : 50)) / 100;

    return (s16)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
}

static void render(EidosPlatform *p);

void eidos_platform_set_pixel_scale(EidosPlatform *p, int scale)
{
    if (p == NULL) {
        return;
    }
    p->pixel_scale = scale < 0 ? 0 : scale;
    if (p->presented && (p->owner == 0 || SDL_GetCurrentThreadID() == p->owner)) {
        render(p);
    }
}

void eidos_platform_set_outlines(EidosPlatform *p, int mode)
{
    if (p != NULL && p->gl != NULL) {
        eidos_gpu_set_edges(p->gl, mode);
    }
}

enum { AUDIO_MUTE_BIT = 512 };

static int audio_focus_muted(const EidosPlatform *p)
{
    return p->mute_unfocused && p->window != NULL && !eidos_embed_on()
        && (SDL_GetWindowFlags(p->window) & SDL_WINDOW_INPUT_FOCUS) == 0;
}

static void publish_audio_level(EidosPlatform *p, int mute)
{
    p->audio_muted = mute;
    SDL_SetAtomicInt(&p->audio_level, p->volume | (mute ? AUDIO_MUTE_BIT : 0));
}

static void update_audio_focus(EidosPlatform *p)
{
    const int mute = audio_focus_muted(p);

    if (p->audio_muted != mute) {
        publish_audio_level(p, mute);
    }
}

void eidos_platform_set_volume(EidosPlatform *p, int percent, int mute_unfocused)
{
    if (p == NULL) {
        return;
    }
    p->mute_unfocused = mute_unfocused;
    p->volume = percent < 0 ? 0 : percent > 400 ? 400 : percent;
    publish_audio_level(p, audio_focus_muted(p));
}

/* SDL asks for `additional` more bytes; they are made in 1024-frame pieces. */
static void audio_callback(void *user, SDL_AudioStream *stream, int additional,
                           int total)
{
    EidosPlatform *p = (EidosPlatform *)user;
    s16 buf[1024 * EIDOS_AUDIO_CHANNELS];
    const int level = SDL_GetAtomicInt(&p->audio_level);
    const int gain = (level & AUDIO_MUTE_BIT) != 0 ? 0 : level;

    (void)total;
    while (additional > 0) {
        int len = additional < (int)sizeof(buf) ? additional : (int)sizeof(buf);
        u32 frames = (u32)len / (sizeof(s16) * EIDOS_AUDIO_CHANNELS);

        if (frames == 0) {
            break;
        }
        if (p->audio_fn != NULL) {
            p->audio_fn(p->audio_user, buf, frames);
        } else {
            memset(buf, 0, sizeof(buf));
        }
        p->audio_frames += frames;
        if (gain == 0) {
            memset(buf, 0, frames * sizeof(s16) * EIDOS_AUDIO_CHANNELS);
        } else if (gain != 100) {
            u32 n;
            for (n = 0; n < frames * 2u; n++) {
                buf[n] = eidos_audio_gain(buf[n], gain);
            }
        }
        SDL_PutAudioStreamData(stream, buf,
                               (int)(frames * sizeof(s16) * EIDOS_AUDIO_CHANNELS));
        additional -= (int)(frames * sizeof(s16) * EIDOS_AUDIO_CHANNELS);
    }
}

void eidos_platform_set_audio(EidosPlatform *p, EidosAudioFn fn, void *user)
{
    if (p == NULL) {
        return;
    }
    if (p->audio_dev != NULL) {
        SDL_LockAudioStream(p->audio_dev);
    }
    p->audio_fn = fn;
    p->audio_user = user;
    if (p->audio_dev != NULL) {
        SDL_UnlockAudioStream(p->audio_dev);
    }
}

/* Catmull-Rom through four input frames, t in [0,1) between y1 and y2. */
static s16 cubic16(s16 y0, s16 y1, s16 y2, s16 y3, double t)
{
    double a = -0.5 * y0 + 1.5 * y1 - 1.5 * y2 + 0.5 * y3;
    double b = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
    double c = -0.5 * y0 + 0.5 * y2;
    double v = ((a * t + b) * t + c) * t + y1;

    return (s16)(v > 32767.0 ? 32767 : v < -32768.0 ? -32768 : (int)v);
}

/*
 * The game's 32768 Hz stream to the device's rate, converted once, here,
 * with state kept across calls (the position and the last input frames), so
 * chunk boundaries are seamless.  A device that took 32768 Hz needs none.
 */
void eidos_platform_queue_audio(EidosPlatform *p, const s16 *in, u32 frames)
{
    static s16 out[2u * 4096u];
    int level, percent, muted;

    if (p == NULL || p->audio_dev == NULL || !p->audio_push || frames == 0) {
        return;
    }
    level = SDL_GetAtomicInt(&p->audio_level);
    percent = level & ~AUDIO_MUTE_BIT;
    muted = (level & AUDIO_MUTE_BIT) != 0;
    p->audio_frames += frames;
    if (p->dev_rate == EIDOS_AUDIO_RATE) {
        if (percent == 100 && !muted) {
            SDL_PutAudioStreamData(p->audio_dev, in,
                                   (int)(frames * (u32)(sizeof(s16) * EIDOS_AUDIO_CHANNELS)));
        } else {
            u32 done = 0;
            while (done < frames) {
                const int gain = muted ? 0 : percent;
                u32 n = frames - done < 4096u ? frames - done : 4096u, k;
                for (k = 0; k < n * 2u; k++) {
                    out[k] = eidos_audio_gain(in[done * 2u + k], gain);
                }
                SDL_PutAudioStreamData(p->audio_dev, out, (int)(n * 4u));
                done += n;
            }
        }
        return;
    }
    {
        const double step = (double)EIDOS_AUDIO_RATE / (double)p->dev_rate;
        u32 n = 0;
        u32 i = 0;      /* input frames consumed into the history */
        double pos = p->rs_pos;    /* between hist[1] and hist[2] */

        /* hist[0..3] are input frames k-1, k, k+1, k+2; pos is the phase
         * after hist[1].  Advance the window while pos >= 1. */
        for (;;) {
            while (pos >= 1.0) {
                if (i >= frames) {
                    goto flush;
                }
                p->rs_hist[0][0] = p->rs_hist[1][0];
                p->rs_hist[0][1] = p->rs_hist[1][1];
                p->rs_hist[1][0] = p->rs_hist[2][0];
                p->rs_hist[1][1] = p->rs_hist[2][1];
                p->rs_hist[2][0] = p->rs_hist[3][0];
                p->rs_hist[2][1] = p->rs_hist[3][1];
                p->rs_hist[3][0] = eidos_audio_gain(in[i * 2u], percent);
                p->rs_hist[3][1] = eidos_audio_gain(in[i * 2u + 1u], percent);
                i++;
                pos -= 1.0;
            }
            if (muted) {
                out[n * 2u] = out[n * 2u + 1u] = 0;
            } else {
                out[n * 2u] = cubic16(p->rs_hist[0][0], p->rs_hist[1][0],
                                       p->rs_hist[2][0], p->rs_hist[3][0], pos);
                out[n * 2u + 1u] = cubic16(p->rs_hist[0][1], p->rs_hist[1][1],
                                            p->rs_hist[2][1], p->rs_hist[3][1], pos);
            }
            n++;
            pos += step;
            if (n == 4096u) {
                SDL_PutAudioStreamData(p->audio_dev, out, (int)(n * 4u));
                n = 0;
            }
        }
flush:
        p->rs_pos = pos;
        if (n != 0) {
            SDL_PutAudioStreamData(p->audio_dev, out, (int)(n * 4u));
        }
    }
}

/* Queued frames, in the game's 32768 Hz units. */
u32 eidos_platform_audio_queued(const EidosPlatform *p)
{
    u64 dev;

    if (p == NULL || p->audio_dev == NULL || !p->audio_push) {
        return 0;
    }
    dev = (u64)SDL_GetAudioStreamQueued(p->audio_dev) / (u32)(sizeof(s16) * EIDOS_AUDIO_CHANNELS);
    return (u32)(dev * EIDOS_AUDIO_RATE / (u64)p->dev_rate);
}

int eidos_platform_audio_open(const EidosPlatform *p)
{
    return p != NULL && p->audio_dev != NULL;
}

u64 eidos_platform_audio_frames(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->audio_frames;
}

static void open_audio(EidosPlatform *p)
{
    SDL_AudioSpec want, dev;

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "eidos: no audio subsystem (%s); running silent\n",
                SDL_GetError());
        return;
    }
    /* 1024 frames is 31 ms at 32768 Hz, under two DS frames: short enough
     * that a sound effect started this frame is not audibly late, long
     * enough that the callback is not called twice per frame. */
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
    memset(&want, 0, sizeof(want));
    want.freq = EIDOS_AUDIO_RATE;
    want.format = SDL_AUDIO_S16;
    want.channels = EIDOS_AUDIO_CHANNELS;
    /* Push mode takes the device's own rate and resamples once itself
     * (queue_audio); callback mode lets SDL convert. */
    p->dev_rate = EIDOS_AUDIO_RATE;
    if (p->audio_push &&
        SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &dev, NULL) &&
        dev.freq > 0) {
        p->dev_rate = dev.freq;
        want.freq = dev.freq;
    }
    p->audio_dev = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                             &want,
                                             p->audio_push ? NULL : audio_callback,
                                             p->audio_push ? NULL : p);
    if (p->audio_dev == NULL) {
        fprintf(stderr, "eidos: no audio device (%s); running silent\n",
                SDL_GetError());
        return;
    }
    p->rs_pos = 1.0;
    SDL_ResumeAudioStreamDevice(p->audio_dev);
}

/* ------------------------------------------------------------------ */
/* Window                                                              */
/* ------------------------------------------------------------------ */

static void layout_size(const EidosPlatform *p, u32 *w, u32 *h)
{
    EidosScreenPlacement pl;

    place(p, &pl);
    *w = (u32)pl.width;
    *h = (u32)pl.height;
}

static void set_filter(SDL_Texture *t, int linear)
{
    (void)SDL_SetTextureScaleMode(t, linear ? SDL_SCALEMODE_LINEAR
                                            : SDL_SCALEMODE_NEAREST);
}

/* The renderer takes float rectangles. */
static SDL_FRect frect(const SDL_Rect *r)
{
    SDL_FRect f;

    f.x = (float)r->x;
    f.y = (float)r->y;
    f.w = (float)r->w;
    f.h = (float)r->h;
    return f;
}

#define PRE_MAX_SIDE 8192
/* Above this many pixels per screen (a 6x6 frame is 1.8M) the nearest
 * prescale pass costs more than it gains: plain linear instead.  The same
 * for a software renderer, where the pass is a CPU copy. */
#define PRE_MAX_PIXELS (2 * 1024 * 1024)

static int renderer_is_software(const EidosPlatform *p)
{
    const char *name = SDL_GetRendererName(p->renderer);

    return name != NULL && strcmp(name, SDL_SOFTWARE_RENDERER) == 0;
}

/* Draw screen i's texture into dst, choosing the filter (see platform.h). */
static void draw_screen(EidosPlatform *p, int i, const SDL_Rect *dst)
{
    const int tw = (int)SCREEN_W * p->tex_n[i], th = (int)SCREEN_H * p->tex_n[i];
    SDL_Texture *src = p->tex[i];
    SDL_FRect fdst = frect(dst);

    if (dst->w < tw || dst->h < th) {
        set_filter(src, 1);                       /* downscale */
    } else if (dst->w % tw == 0 && dst->h % th == 0 &&
               dst->w / tw == dst->h / th) {
        set_filter(src, 0);                       /* whole multiple */
    } else {
        int k = (dst->w + tw - 1) / tw, kh = (dst->h + th - 1) / th;

        if (kh > k) {
            k = kh;
        }
        set_filter(src, 0);
        if (k * tw <= PRE_MAX_SIDE && k * th <= PRE_MAX_SIDE &&
            (s64)k * tw * k * th <= PRE_MAX_PIXELS && !renderer_is_software(p)) {
            if (p->pre[i] == NULL || p->pre_w[i] != k * tw ||
                p->pre_h[i] != k * th) {
                if (p->pre[i] != NULL) {
                    SDL_DestroyTexture(p->pre[i]);
                }
                p->pre[i] = SDL_CreateTexture(p->renderer,
                                              SDL_PIXELFORMAT_ABGR8888,
                                              SDL_TEXTUREACCESS_TARGET,
                                              k * tw, k * th);
                p->pre_w[i] = k * tw;
                p->pre_h[i] = k * th;
                if (p->pre[i] != NULL) {
                    set_filter(p->pre[i], 1);
                }
            }
            if (p->pre[i] != NULL &&
                SDL_SetRenderTarget(p->renderer, p->pre[i])) {
                SDL_RenderTexture(p->renderer, src, NULL, NULL);
                SDL_SetRenderTarget(p->renderer, NULL);
                SDL_RenderTexture(p->renderer, p->pre[i], NULL, &fdst);
                return;
            }
            SDL_SetRenderTarget(p->renderer, NULL);
        }
        set_filter(src, 1);                       /* plain linear */
    }
    SDL_RenderTexture(p->renderer, src, NULL, &fdst);
}

/* ------------------------------------------------------------------ */
/* The run-status panel                                                */
/* ------------------------------------------------------------------ */

/*
 * The two screens' own area: their bounding box, in the units the two
 * rectangles are given in.  The arrangement also holds the run-status
 * panel's strip, and the screenshot is the DS's screens: the panel's strip
 * is not part of it.
 */
static void screens_rect(const EidosRect *a, const EidosRect *b,
                         EidosRect *out)
{
    int x0 = a->x < b->x ? a->x : b->x;
    int y0 = a->y < b->y ? a->y : b->y;
    int x1 = a->x + a->w;
    int y1 = a->y + a->h;

    if (b->x + b->w > x1) {
        x1 = b->x + b->w;
    }
    if (b->y + b->h > y1) {
        y1 = b->y + b->h;
    }
    out->x = x0;
    out->y = y0;
    out->w = x1 - x0;
    out->h = y1 - y0;
}

/*
 * The panel's picture and the rectangle it goes to in the output, or -1
 * when there is no panel to show: the player hid it, or no mod has filled
 * a line.
 *
 * The room is the arrangement's (eidos_mod_panel_space), the same one the
 * geometry grew the arrangement by, so the picture lands in the room and
 * never on the game.
 */
static int panel_view(const EidosViewport *vp, const EidosScreenPlacement *pl,
                      EidosModPanelView *view)
{
    EidosModPanelSpace space;

    eidos_mod_panel_space(pl, &space);
    return eidos_mod_panel_view(view, vp, &space, pl->width, pl->height);
}

/*
 * The panel's picture, uploaded only when it changed.  The view carries
 * the model's generation, and the picture is redrawn only when the model's
 * lines change (engine/platform/mod_panel_draw.h), so the picture is
 * uploaded once per change and not once per frame.
 */
static void upload_panel(EidosPlatform *p, const EidosModPanelView *view)
{
    if (p->panel_gen_ok && p->panel_gen == view->generation &&
        p->panel_w == view->w && p->panel_h == view->h) {
        return;                         /* the same picture as last frame */
    }
    p->panel_gen = view->generation;
    p->panel_gen_ok = 1;
    p->panel_w = view->w;
    p->panel_h = view->h;
    if (p->gl != NULL) {
        eidos_gpu_upload_panel(p->gl, view->rgba, view->w, view->h);
        return;
    }
    /*
     * The software path: a texture of its own.  ABGR8888 is a packed
     * 32-bit pixel 0xAABBGGRR, which on a little-endian host is the byte
     * order R, G, B, A -- what the panel's own drawing writes, the same
     * reasoning as the screens' textures above.
     */
    if (p->panel_tex == NULL || p->panel_tex_w != view->w ||
        p->panel_tex_h != view->h) {
        if (p->panel_tex != NULL) {
            SDL_DestroyTexture(p->panel_tex);
            p->panel_tex = NULL;
        }
        p->panel_tex = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_ABGR8888,
                                        SDL_TEXTUREACCESS_STREAMING,
                                        view->w, view->h);
        p->panel_tex_w = view->w;
        p->panel_tex_h = view->h;
        if (p->panel_tex == NULL) {
            fprintf(stderr, "eidos: SDL_CreateTexture failed: %s\n",
                    SDL_GetError());
            return;
        }
        set_filter(p->panel_tex, 0);         /* nearest: the text is sharp */
    }
    SDL_UpdateTexture(p->panel_tex, NULL, view->rgba, view->w * 4);
}

/* The one-screen layout's state the backend draws with: set before every
 * draw of a frame (the present; a screenshot's own draw, which may come
 * after a frame whose present was skipped). */
static void one_state(EidosPlatform *p, int ow, int oh)
{
    /* The one-screen layout's state for this frame: the world's
     * rectangle for the DS screen's 2D layers, or off. */
    if (p->layout == EIDOS_LAYOUT_ONE) {
        EidosWorldGeometry wg;
        SDL_Rect ds;

        int wh = oh, ww = ow;
        SDL_Rect box;

        if (world_box(p, &box)) {
            /* the world in a box of the window (EidosUiView.box_*) */
            ww = box.w;
            wh = box.h;
            eidos_gpu_one_box(p->gl, &box);
        } else {
            if (p->ui_view.bottom > 0 && p->ui_view.bottom < oh / 2) {
                wh = oh - p->ui_view.bottom;    /* above a phone's hint bar */
            }
            eidos_gpu_one_box(p->gl, NULL);
        }
        {
            SDL_Rect to[EIDOS_VIEW_INSETS], from[EIDOS_VIEW_INSETS];
            int i;

            for (i = 0; i < p->ui_view.n_inset; i++) {
                to[i] = (SDL_Rect){ p->ui_view.inset[i].x, p->ui_view.inset[i].y, p->ui_view.inset[i].w,
                                    p->ui_view.inset[i].h };
                from[i] = (SDL_Rect){ p->ui_view.inset[i].src_x, p->ui_view.inset[i].src_y, p->ui_view.inset[i].src_w,
                                      p->ui_view.inset[i].src_h };
            }
            eidos_gpu_one_insets(p->gl, p->ui_view.n_inset, to, from);
        }
        eidos_world_geometry(ww, wh, p->ui_view.zoom, &wg);
        eidos_gpu_one_bottom(p->gl, ww == ow ? oh - wh : 0);
        ds.x = wg.ds.x;
        ds.y = wg.ds.y;
        ds.w = wg.ds.w;
        ds.h = wg.ds.h;
        if (p->ui_view.cover_2d && !p->ui_view.hide_2d && ds.w > 0 && ds.w < ww) {
            /* the 2D to the window's width, about the same middle (EidosUiView.cover_2d) */
            const int h = (int)((long)ds.h * ww / ds.w);

            ds.y -= (h - ds.h) / 2;
            ds.h = h;
            ds.x = 0;
            ds.w = ww;
        }
        eidos_gpu_one_set(p->gl, 1, world_active(p), world_screen(p),
                         &ds, p->ui_view.hide_2d, p->ui_view.blur,
                         (p->ui_view.no_fade ? 1 : 0) | (p->ui_view.hold_world ? 2 : 0) |
                         (p->ui_view.keep_world ? 4 : 0) |
                         ((p->ui_view.dark & 31) << 8) |
                         ((p->ui_view.cap_mix & 31) << 13) |
                         (p->ui_view.ds_only ? 1 << 18 : 0) |
                         (p->ui_view.spare_world ? 1 << 19 : 0) |
                         (p->ui_view.held_backdrop ? (p->ui_view.held_backdrop & 3) << 20 : 0) |
                         (p->ui_view.wide_bg ? 1 << 22 : 0) |
                         (p->ui_view.ds_only == 2 ? 1 << 23 : 0));
    } else {
        eidos_gpu_one_set(p->gl, 0, 0, 0, NULL, 0, 0, 0);
    }
}

/* Draw both screen textures into the current output.  Used by present and
 * by every runtime change, so a new mode shows at once. */
static void render(EidosPlatform *p)
{
    EidosViewport vp;
    EidosScreenPlacement pl;
    EidosModPanelView view;
    int i, ow, oh, have_panel;

    place(p, &pl);
    out_size(p, &ow, &oh);
    viewport(p, &pl, ow, oh, &vp);
    have_panel = p->layout != EIDOS_LAYOUT_ONE && panel_view(&vp, &pl, &view) == 0;
    if (have_panel) {
        upload_panel(p, &view);
    }
    if (p->gl != NULL) {
        SDL_Rect rects[2];
        SDL_Rect prect;

        one_state(p, ow, oh);

        for (i = 0; i < 2; i++) {
            rects[i].x = vp.screen[i].x;
            rects[i].y = vp.screen[i].y;
            rects[i].w = vp.screen[i].w;
            rects[i].h = vp.screen[i].h;
        }
        if (eidos_embed_on()) {
            /* shown inside another program: the picture goes to it */
            unsigned char *px = eidos_embed_pixels(ow, oh);

            if (px != NULL && eidos_gpu_grab(p->gl, ow, oh, rects, px) == 0) {
                eidos_embed_publish(ow, oh);
            }
            return;
        }
        if (have_panel && view.dst.w > 0 && view.dst.h > 0) {
            prect.x = view.dst.x;
            prect.y = view.dst.y;
            prect.w = view.dst.w;
            prect.h = view.dst.h;
            eidos_gpu_present_panel(p->gl, ow, oh, rects, &prect);
        } else {
            eidos_gpu_present(p->gl, ow, oh, rects);
        }
        return;
    }
    SDL_RenderClear(p->renderer);
    for (i = 0; i < 2; i++) {
        SDL_Rect dst;

        dst.x = vp.screen[i].x;
        dst.y = vp.screen[i].y;
        dst.w = vp.screen[i].w;
        dst.h = vp.screen[i].h;
        if (dst.w > 0 && dst.h > 0 && p->tex[i] != NULL) {
            draw_screen(p, i, &dst);
        }
    }
    /* The panel's picture, in the room the arrangement reserved for it. */
    if (have_panel && p->panel_tex != NULL && view.dst.w > 0 &&
        view.dst.h > 0) {
        SDL_FRect dst;

        dst.x = (float)view.dst.x;
        dst.y = (float)view.dst.y;
        dst.w = (float)view.dst.w;
        dst.h = (float)view.dst.h;
        SDL_RenderTexture(p->renderer, p->panel_tex, NULL, &dst);
    }
    SDL_RenderPresent(p->renderer);
    eidos_fps_frame();
}

/* (Re)create screen i's texture and shadow for multiple n. */
static int frame_alloc(EidosPlatform *p, int i, int n)
{
    const int w = (int)SCREEN_W * n, h = (int)SCREEN_H * n;

    if (p->tex[i] != NULL) {
        SDL_DestroyTexture(p->tex[i]);
        p->tex[i] = NULL;
    }
    free(p->shadow[i]);
    p->shadow[i] = NULL;
    /*
     * ABGR8888 is a packed 32-bit pixel 0xAABBGGRR, which on a
     * little-endian host is the byte order R, G, B, A -- exactly what
     * g2d_frame_compose writes.  Naming the packed format rather than
     * SDL_PIXELFORMAT_RGBA32 keeps that reasoning visible.
     */
    if (p->gl == NULL) {
        p->tex[i] = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_ABGR8888,
                                      SDL_TEXTUREACCESS_STREAMING, w, h);
        if (p->tex[i] == NULL) {
            fprintf(stderr, "eidos: SDL_CreateTexture failed: %s\n",
                    SDL_GetError());
            return -1;
        }
    }
    p->shadow[i] = (u8 *)calloc((size_t)w * (size_t)h, 4);
    if (p->shadow[i] == NULL) {
        return -1;
    }
    p->tex_n[i] = n;
    return 0;
}

/* The arrangement changed shape: a windowed (not maximized) window takes the
 * new shape at about the same area, within the desktop work area.  The
 * settings layer learns the new size at once (the SIZE_CHANGED event would
 * tell it later). */
static void reshape_window(EidosPlatform *p)
{
    EidosScreenPlacement pl;
    SDL_Rect area;
    int cw = 0, ch = 0, nw, nh, mw = 0, mh = 0;
    SDL_DisplayID idx;

    if (p->display_mode != EIDOS_DISPLAY_WINDOWED ||
        (SDL_GetWindowFlags(p->window) &
         (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN))) {
        return;
    }
    idx = SDL_GetDisplayForWindow(p->window);
    if (idx != 0 && SDL_GetDisplayUsableBounds(idx, &area)) {
        mw = area.w;
        mh = area.h;
    }
    SDL_GetWindowSize(p->window, &cw, &ch);
    place(p, &pl);
    eidos_window_reshape(cw, ch, &pl, mw, mh, &nw, &nh);
    if (nw != cw || nh != ch) {
        SDL_SetWindowSize(p->window, nw, nh);
        eidos_settings_on_resize(p, nw, nh);
    }
}

int eidos_platform_display_mode(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->display_mode;
}

/* Exclusive fullscreen for FULLSCREEN: a mode of the display must be named,
 * and it is the desktop's own.  NULL is SDL's borderless desktop fullscreen.
 * Phones have no exclusive fullscreen, and a hidden or embedded window must
 * not take the display. */
static const SDL_DisplayMode *exclusive_mode(EidosPlatform *p, int mode)
{
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    (void)p;
    (void)mode;
    return NULL;
#else
    SDL_DisplayID id;

    if (mode != EIDOS_DISPLAY_FULLSCREEN || eidos_embed_on() ||
        getenv("EIDOS_WINDOW_HIDDEN") != NULL) {
        return NULL;
    }
    id = SDL_GetDisplayForWindow(p->window);
    return id != 0 ? SDL_GetDesktopDisplayMode(id) : NULL;
#endif
}

static int set_display_now(EidosPlatform *p, int mode, int win_w,
                               int win_h)
{
    u32 w, h;
    int was_full, rc = 0;

    if (p == NULL || p->window == NULL) {
        return -1;
    }
    was_full = p->display_mode != EIDOS_DISPLAY_WINDOWED;
    layout_size(p, &w, &h);

    if (mode == EIDOS_DISPLAY_FULLSCREEN || mode == EIDOS_DISPLAY_BORDERLESS) {
        const SDL_DisplayMode *own;

        if (!was_full) {
            SDL_GetWindowPosition(p->window, &p->win_x, &p->win_y);
        }
        own = exclusive_mode(p, mode);
        if (own != NULL && !SDL_SetWindowFullscreenMode(p->window, own)) {
            fprintf(stderr, "eidos: no exclusive fullscreen (%s), borderless\n",
                    SDL_GetError());
            own = NULL;
        }
        if (own == NULL) {
            (void)SDL_SetWindowFullscreenMode(p->window, NULL);
        }
        p->full_on = own != NULL ? own->displayID : 0;
        if (!SDL_SetWindowFullscreen(p->window, true)) {
            fprintf(stderr, "eidos: fullscreen refused (%s)\n",
                    SDL_GetError());
            rc = -1;
        } else {
            p->display_mode = mode;
        }
    } else {
        int cw = 0, ch = 0;

        SDL_SetWindowFullscreen(p->window, false);
        SDL_SetWindowBordered(p->window, true);
        SDL_GetWindowSize(p->window, &cw, &ch);
        if (win_w > 0 && win_h > 0) {
            if (was_full || win_w != cw || win_h != ch) {
                SDL_SetWindowSize(p->window, win_w, win_h);
            }
        } else if (was_full) {
            int dw, dh;

            default_window_size(p, &dw, &dh);
            SDL_SetWindowSize(p->window, dw, dh);
        }
        if (was_full) {
            SDL_SetWindowPosition(p->window, p->win_x, p->win_y);
        }
        p->display_mode = EIDOS_DISPLAY_WINDOWED;
    }
    if (getenv("EIDOS_WINDOW_HIDDEN") != NULL || eidos_embed_on()) {
        SDL_HideWindow(p->window);      /* a mode change shows the window on Windows */
    }
    if (p->presented) {
        render(p);
    }
    return rc;
}

static int set_layout_now(EidosPlatform *p, int layout, int swap, int gap)
{
    u32 nw, nh;

    if (p == NULL) {
        return -1;
    }
    p->layout = layout == EIDOS_LAYOUT_SIDE_BY_SIDE
                ? EIDOS_LAYOUT_SIDE_BY_SIDE
                : layout == EIDOS_LAYOUT_ONE ? EIDOS_LAYOUT_ONE
                                             : EIDOS_LAYOUT_STACKED;
    p->swap = swap != 0;
    p->gap = gap > 0 ? gap : 0;
    layout_size(p, &nw, &nh);
    /*
     * The window takes the arrangement's shape, and the arrangement is the
     * two screens and the run-status panel together.  The size it was last
     * shaped for is the one to compare with, so a panel that appeared or
     * went away -- which changes the arrangement without changing the
     * layout -- reshapes the window too.
     */
    if (p->window != NULL &&
        ((int)nw != p->arr_w || (int)nh != p->arr_h)) {
        reshape_window(p);
    }
    p->arr_w = (int)nw;
    p->arr_h = (int)nh;
    if (p->presented) {
        render(p);
    }
    return 0;
}

/* The window and the GL context belong to the thread that made them (the
 * frame thread).  The settings screen runs on a game thread, so a change it
 * asks for is stored and applied by the owner in eidos_platform_pump. */
int eidos_platform_set_display(EidosPlatform *p, int mode, int win_w,
                               int win_h)
{
    if (p == NULL || p->window == NULL) {
        return -1;
    }
    if (p->owner != 0 && SDL_GetCurrentThreadID() != p->owner) {
        p->pd_mode = mode;
        p->pd_w = win_w;
        p->pd_h = win_h;
        p->pend_display = 1;
        return 0;
    }
    return set_display_now(p, mode, win_w, win_h);
}

int eidos_platform_set_layout(EidosPlatform *p, int layout, int swap, int gap)
{
    if (p == NULL) {
        return -1;
    }
    if (p->owner != 0 && SDL_GetCurrentThreadID() != p->owner) {
        p->pl_layout = layout;
        p->pl_swap = swap;
        p->pl_gap = gap;
        p->pend_layout = 1;
        return 0;
    }
    return set_layout_now(p, layout, swap, gap);
}

int eidos_platform_set_bindings(EidosPlatform *p, const EidosKeyBinding *keys,
                                u32 nkeys, const EidosPadBinding *pads,
                                u32 npads)
{
    EidosKeyBinding *k = NULL;
    EidosPadBinding *g = NULL;

    if (p == NULL) {
        return -1;
    }
    /* One extra element so an empty table is still a valid, non-NULL one. */
    k = (EidosKeyBinding *)calloc(nkeys + 1u, sizeof(*k));
    g = (EidosPadBinding *)calloc(npads + 1u, sizeof(*g));
    if (k == NULL || g == NULL) {
        free(k);
        free(g);
        return -1;
    }
    if (nkeys > 0) {
        memcpy(k, keys, nkeys * sizeof(*k));
    }
    if (npads > 0) {
        memcpy(g, pads, npads * sizeof(*g));
    }
    free(p->keymap_own);
    free(p->padmap_own);
    p->keymap_own = k;
    p->padmap_own = g;
    p->keymap = k;
    p->keymap_count = nkeys;
    p->padmap = g;
    p->padmap_count = npads;
    note_face_default(p);
    return 0;
}

/* The window with the SDL3 GPU backend (plat_sdlgpu.c) over it; p->window
 * stays NULL when that does not come up. */
static void window_native(EidosPlatform *p, const char *title, int w, int h,
                          SDL_WindowFlags flags, const char *driver)
{
    p->window = SDL_CreateWindow(title, w, h, flags);
    if (p->window == NULL) {
        return;
    }
    p->gl = eidos_gpu_create_sdl(p->window, driver);
    if (p->gl == NULL) {
        SDL_DestroyWindow(p->window);
        p->window = NULL;
    }
}

int eidos_platform_init(EidosPlatform **out, const EidosPlatformConfig *cfg)
{
    EidosPlatformConfig defaults;
    EidosPlatform *p;
    u32 w, h;
    int init_w, init_h;

    if (out == NULL) {
        return -1;
    }
    *out = NULL;
    if (cfg == NULL) {
        memset(&defaults, 0, sizeof(defaults));
        cfg = &defaults;
    }

    p = (EidosPlatform *)calloc(1, sizeof(*p));
    if (p == NULL) {
        return -1;
    }
    p->owner = SDL_GetCurrentThreadID();
    {
        /* a phone starts on its touch screen: the phone hosts set
         * EIDOS_TOUCH_DEVICE=1 (the module is the same wasm everywhere) */
        const char *touch = getenv("EIDOS_TOUCH_DEVICE");

        p->touch_last = touch != NULL && touch[0] == '1';
    }
    p->tex_n[0] = p->tex_n[1] = 1;
    p->layout = cfg->layout == EIDOS_LAYOUT_SIDE_BY_SIDE
                ? EIDOS_LAYOUT_SIDE_BY_SIDE
                : cfg->layout == EIDOS_LAYOUT_ONE ? EIDOS_LAYOUT_ONE
                                                  : EIDOS_LAYOUT_STACKED;
    p->gap = cfg->gap > 0 ? cfg->gap : 0;
    p->swap = cfg->swap_screens != 0;
    p->volume = 100;
    publish_audio_level(p, 0);
    p->swallow_sc = -1;
    if (cfg->keymap != NULL && cfg->keymap_count > 0) {
        p->keymap = cfg->keymap;
        p->keymap_count = cfg->keymap_count;
    } else {
        p->keymap = eidos_default_keymap(&p->keymap_count);
    }
    if (cfg->padmap != NULL && cfg->padmap_count > 0) {
        p->padmap = cfg->padmap;
        p->padmap_count = cfg->padmap_count;
    } else {
        p->padmap = eidos_default_padmap(&p->padmap_count);
    }
    note_face_default(p);

    SDL_SetMainReady();
    /*
     * SDL3 declares per-monitor DPI awareness itself, so the system never
     * stretches the finished window bitmap (which would blur the sharp
     * picture the presenter draws); the presenter draws at the window's
     * real pixels (SDL_GetWindowSizeInPixels).
     */
    VITA_STEP("game window: SDL video");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "eidos: SDL_Init failed: %s\n", SDL_GetError());
        free(p);
        return -1;
    }

    layout_size(p, &w, &h);
    p->arr_w = (int)w;
    p->arr_h = (int)h;
    /* The window opens at the size the player left it at, when that size
     * is one for this layout (at least the DS's own size for it) and fits
     * the desktop; otherwise at the default for the layout.  A maximized
     * size is never stored (the maximized state is, cfg->maximized), and a
     * size from another arrangement or a larger screen is not reused. */
    default_window_size(p, &init_w, &init_h);
    if (cfg->win_w >= (int)w && cfg->win_h >= (int)h) {
        SDL_Rect area;

        if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &area)
            || (cfg->win_w <= area.w && cfg->win_h <= area.h)) {
            init_w = cfg->win_w;
            init_h = cfg->win_h;
        }
    }
    {
        /* For checks only: EIDOS_WINDOW_SIZE=WxH opens the window at that size. */
        const char *ws = getenv("EIDOS_WINDOW_SIZE");
        int ew = 0, eh = 0;

        if (ws != NULL && sscanf(ws, "%dx%d", &ew, &eh) == 2 && ew > 0 && eh > 0) {
            init_w = ew;
            init_h = eh;
        }
    }
#if defined(__vita__)
    /* the Vita's screen: SDL keeps the size it is asked for, and vitaGL
     * draws a 960x544 frame */
    init_w = 960;
    init_h = 544;
#endif

    /*
     * The GPU presenter is the default: the CPU hands over small images and
     * the GPU scales them.  Without OpenGL 3.3 the native renderer is tried,
     * then SDL's renderer (also the dummy video driver the headless tests
     * use, or EIDOS_RENDERER=sdl).
     */
    {
        const char *drv = SDL_GetCurrentVideoDriver();
        const char *want = getenv("EIDOS_RENDERER");
        int try_gl = !(drv != NULL && strcmp(drv, "dummy") == 0) &&
                     !(want != NULL && strcmp(want, "sdl") == 0);
        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE |
                                SDL_WINDOW_HIGH_PIXEL_DENSITY;
        const char *title = cfg->title != NULL ? cfg->title : "eidos";

        if (getenv("EIDOS_WINDOW_HIDDEN") != NULL || eidos_embed_on()) {
            /* For unattended checks, or shown inside another program
             * (plat_embed.c): a real window system and GPU, no window on
             * the desktop. */
            flags |= SDL_WINDOW_HIDDEN;
        } else if (cfg->maximized
                   && cfg->display_mode == EIDOS_DISPLAY_WINDOWED) {
            flags |= SDL_WINDOW_MAXIMIZED;   /* as the player left it */
        }

        /* The SDL3 GPU backend (plat_sdlgpu.c) when the Renderer setting
         * says Native, or EIDOS_RENDERER=gpu[:driver] (driver direct3d12,
         * vulkan or metal); EIDOS_RENDERER=gl keeps OpenGL whatever the
         * setting.  OpenGL takes over when it does not come up. */
        /* Switch 2 (host/main.c) takes the Native path whatever a saved
         * setting says: the OpenGL choice causes crashes there */
        if (want == NULL && (getenv("EIDOS_SWITCH2") != NULL || eidos_settings_get(EIDOS_OPT_RENDERER) == 1)) {
            want = "gpu";
        }
        if (want != NULL && strncmp(want, "gpu", 3) == 0 && try_gl) {
            window_native(p, title, init_w, init_h, flags, want[3] == ':' ? want + 4 : NULL);
        }
        if (try_gl && p->window == NULL) {
#if defined(__vita__)
            /* vitaGL is the OpenGL there, not SDL's own GLES (plat_gl.c) */
            VITA_STEP("game window: window, for OpenGL");
            p->window = SDL_CreateWindow(title, init_w, init_h, flags);
#else
            p->window = SDL_CreateWindow(title, init_w, init_h,
                                         flags | SDL_WINDOW_OPENGL);
#endif
            if (p->window != NULL) {
                p->gl = eidos_gpu_create_gl(p->window);
                if (p->gl == NULL) {
                    SDL_DestroyWindow(p->window);   /* an OpenGL window cannot take SDL's renderer back */
                    p->window = NULL;
                }
            }
        }
        /* No OpenGL 3.3 (a PC without its graphics driver, an old card):
         * the native renderer, unless a test asked for one of the two */
        if (try_gl && p->window == NULL && want == NULL) {
            window_native(p, title, init_w, init_h, flags, NULL);
            if (p->window != NULL) {
                fprintf(stderr, "eidos: no OpenGL 3.3: the native renderer is used\n");
            }
        }
        if (p->window == NULL) {
            VITA_STEP("game window: window, for SDL's renderer");
            p->window = SDL_CreateWindow(title, init_w, init_h, flags);
        }
        if (p->window != NULL) {
            SDL_SetWindowPosition(p->window, SDL_WINDOWPOS_CENTERED,
                                  SDL_WINDOWPOS_CENTERED);
        }
    }
    /* the benchmark's notes (engine/frame/prof.h): what this run is on */
    eidos_bench_note("system", SDL_GetPlatform());
    eidos_bench_note("backend", p->gl != NULL ? eidos_gpu_name(p->gl) : "SDL renderer");
    if (p->gl != NULL && strcmp(eidos_gpu_name(p->gl), "SDL3 GPU") == 0) {
        eidos_bench_note("gpu_driver", eidos_gpu_sdl_driver(p->gl));
    }
    eidos_bench_note("video_driver", SDL_GetCurrentVideoDriver() != NULL ? SDL_GetCurrentVideoDriver()
                                                                         : "none");
    {
        char cores[16];

        snprintf(cores, sizeof cores, "%d", SDL_GetNumLogicalCPUCores());
        eidos_bench_note("cpu_cores", cores);
    }
    if (getenv("EIDOS_RENDERER_REPORT") != NULL) {
        fprintf(stderr, "eidos: presenter %s (video driver %s)\n",
                p->gl != NULL ? "OpenGL 3.3" : "SDL renderer",
                SDL_GetCurrentVideoDriver() != NULL ? SDL_GetCurrentVideoDriver()
                                                    : "none");
    }
    if (p->window == NULL) {
        fprintf(stderr, "eidos: SDL_CreateWindow failed: %s\n", SDL_GetError());
        eidos_platform_quit(p);
        return -1;
    }
    {
        /* The window's icon (the executable's own on Windows comes from
         * assets/eidos.rc; this one is for every platform's title bar and
         * task switcher). */
        SDL_Surface *icon = SDL_CreateSurfaceFrom(
            EIDOS_ICON_SIDE, EIDOS_ICON_SIDE, SDL_PIXELFORMAT_RGBA32,
            (void *)k_eidos_icon_rgba, EIDOS_ICON_SIDE * 4);

        if (icon != NULL) {
            SDL_SetWindowIcon(p->window, icon);
            SDL_DestroySurface(icon);
        }
    }

    /*
     * No vsync on the renderer: the pacer above is the timebase, and a
     * 60.000 Hz or 144 Hz display would otherwise pull the game off the DS's
     * 59.8261 Hz.  Letting SDL pick the driver keeps the dummy video driver
     * (SDL_VIDEODRIVER=dummy, which the headless test uses) working, where
     * it falls back to the software renderer.
     */
    if (p->gl == NULL) {
        VITA_STEP("game window: SDL's renderer");
        p->renderer = SDL_CreateRenderer(p->window, NULL);
        if (p->renderer == NULL) {
            fprintf(stderr, "eidos: SDL_CreateRenderer failed: %s\n",
                    SDL_GetError());
            eidos_platform_quit(p);
            return -1;
        }
        SDL_SetRenderDrawColor(p->renderer, 0, 0, 0, 255);
    }

    if (frame_alloc(p, 0, 1) != 0 || frame_alloc(p, 1, 1) != 0) {
        eidos_platform_quit(p);
        return -1;
    }

    p->perf_freq = SDL_GetPerformanceFrequency();
    if (p->perf_freq == 0) {
        p->perf_freq = 1000000000ull;
    }
    p->perf_start = SDL_GetPerformanceCounter();

    /* Gamepads.  SDL3 names the face buttons by position on every pad,
     * Nintendo pads too (the default table is positional).  A machine where
     * the subsystem cannot start still runs, on the keyboard.  Pads already
     * plugged in arrive as SDL_EVENT_GAMEPAD_ADDED events at the first
     * pump. */
    VITA_STEP("game window: controller");
    if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        p->pad_subsystem = 1;
    } else {
        fprintf(stderr, "eidos: no gamepad support (%s); keyboard only\n",
                SDL_GetError());
    }

    /* A hidden window is a test run: it stays silent (EIDOS_NO_AUDIO does
     * the same for a visible one), but for SDL's driver that writes the sound
     * into a file (SDL_AUDIO_DRIVER=disk). */
    if (cfg->audio && (getenv("EIDOS_WINDOW_HIDDEN") == NULL
                       || (getenv("SDL_AUDIO_DRIVER") != NULL && strcmp(getenv("SDL_AUDIO_DRIVER"), "disk") == 0))
        && getenv("EIDOS_NO_AUDIO") == NULL) {
        p->audio_push = cfg->audio_push;
        VITA_STEP("game window: sound");
        open_audio(p);
    }

    /* The requested mode, through the same path as a runtime change. */
    if (cfg->display_mode != EIDOS_DISPLAY_WINDOWED) {
        (void)eidos_platform_set_display(p, cfg->display_mode, cfg->win_w,
                                         cfg->win_h);
    }

    *out = p;
    return 0;
}

/* The interface closes the game: what the window's close button sends, read at the next pump like it. */
void eidos_platform_ask_quit(void)
{
    SDL_Event e;

    SDL_zero(e);
    e.type = SDL_EVENT_QUIT;
    (void)SDL_PushEvent(&e);
}

void eidos_platform_quit(EidosPlatform *p)
{
    int i;

    if (p == NULL) {
        return;
    }
    if (p->audio_dev != NULL) {
        SDL_DestroyAudioStream(p->audio_dev);
    }
    for (i = 0; i < MAX_PADS; i++) {
        if (p->pads[i] != NULL) {
            SDL_CloseGamepad(p->pads[i]);
        }
    }
    for (i = 0; i < 2; i++) {
        if (p->tex[i] != NULL) {
            SDL_DestroyTexture(p->tex[i]);
        }
        if (p->pre[i] != NULL) {
            SDL_DestroyTexture(p->pre[i]);
        }
        free(p->shadow[i]);
    }
    if (p->panel_tex != NULL) {
        SDL_DestroyTexture(p->panel_tex);
    }
    if (p->renderer != NULL) {
        SDL_DestroyRenderer(p->renderer);
    }
    eidos_gpu_destroy(p->gl);
    if (p->window != NULL) {
        SDL_DestroyWindow(p->window);
    }
    eidos_settings_on_quit(p);
    free(p->keymap_own);
    free(p->padmap_own);
    free(p);
    SDL_Quit();
}

/* The pointer's presses, releases and wheel steps stay until the interface has read them, or, where there is none
 * (the DS's two screens), until a frame was shown.  In fast forward the game steps several times for one frame shown;
 * at the display's frame rate several pictures are shown for one step, and the interface reads once a step: a click
 * between two of either was lost. */
static int g_edges_seen = 1;
static int g_mouse_read;        /* steps of the game for which the interface counts as reading the pointer still */
#define MOUSE_READ_STEPS 8

/* EIDOS_TEST_CLICK_LATE=N, tests: a scripted finger's events come N pumps later, so between two steps of the game too */
static struct { SDL_Event e; int wait; } g_late[16];
static int g_late_n;

static void event_push(SDL_Event *e)
{
    static int late = -1;

    if (late < 0) {
        const char *v = getenv("EIDOS_TEST_CLICK_LATE");

        late = v != NULL ? atoi(v) : 0;
    }
    if (late <= 0 || g_late_n >= (int)(sizeof g_late / sizeof g_late[0])) {
        SDL_PushEvent(e);
        return;
    }
    g_late[g_late_n].e = *e;
    g_late[g_late_n++].wait = late;
}

static void late_events(void)
{
    int i, n = 0;

    for (i = 0; i < g_late_n; i++) {
        if (--g_late[i].wait <= 0) {
            SDL_PushEvent(&g_late[i].e);
        } else {
            g_late[n++] = g_late[i];
        }
    }
    g_late_n = n;
}

int eidos_platform_clicked(const EidosPlatform *p)
{
    return p != NULL && !g_edges_seen && (p->m_pressed || p->m_rpressed || p->ui_f.pressed);
}

/* EIDOS_TEST_FAST=FROM-TO, tests: fast forward's control is held from the game's step FROM on up to TO */
static void test_fast(EidosPlatform *p)
{
    static int read, from, to, n;

    if (!read) {
        const char *v = getenv("EIDOS_TEST_FAST");

        read = v != NULL && sscanf(v, "%d-%d", &from, &to) == 2 ? 1 : 2;
    }
    if (read == 1) {
        n += !p->between;
        if (n >= from && n <= to) {
            p->fast_held = p->fast_on = n < to;
        }
    }
}

int eidos_platform_pump_between(EidosPlatform *p)
{
    int r;

    if (p == NULL) {
        return 0;
    }
    p->between = 1;
    r = eidos_platform_pump(p);
    p->between = 0;
    return r;
}

int eidos_platform_pump(EidosPlatform *p)
{
    SDL_Event ev;

    if (p == NULL) {
        return 0;
    }
    if (p->pend_display) {
        p->pend_display = 0;
        (void)set_display_now(p, p->pd_mode, p->pd_w, p->pd_h);
    }
    if (p->pend_layout) {
        p->pend_layout = 0;
        (void)set_layout_now(p, p->pl_layout, p->pl_swap, p->pl_gap);
    }
    if (g_edges_seen) {
        g_edges_seen = 0;
        p->m_pressed = p->m_released = p->m_rpressed = p->m_wheel = 0;
        p->ui_f.pressed = p->ui_f.released = 0;
    }
    if (!p->between && g_mouse_read > 0) {
        g_mouse_read--;
    }
    late_events();
    if (eidos_embed_on()) {
        /* shown inside another program: its mouse, its size, its end */
        int ew, eh, cw = 0, ch = 0;

        eidos_embed_edges(&p->m_pressed, &p->m_released, &p->m_rpressed, &p->m_wheel);
        if (eidos_embed_want_size(&ew, &eh)) {
            SDL_GetWindowSize(p->window, &cw, &ch);
            if (cw != ew || ch != eh) {
                SDL_SetWindowSize(p->window, ew, eh);
            }
        }
        if (eidos_embed_quit()) {
            p->quit = 1;
        }
    }
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
            p->quit = 1;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            p->pad_last = 0;
            p->touch_last = ev.button.which == SDL_TOUCH_MOUSEID;
            if (ev.button.button == SDL_BUTTON_LEFT && ev.button.which == SDL_TOUCH_MOUSEID &&
                touch_press_on_control(p, ev.button.x, ev.button.y)) {
                p->m_swallow = 1;       /* the on-screen controller's */
            } else if (ev.button.button == SDL_BUTTON_LEFT) {
                p->m_pressed = 1;
            } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                p->m_rpressed = 1;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (g_script_mouse.on == 3) {
                g_script_mouse.on = 2;
            }
            if (ev.button.button == SDL_BUTTON_LEFT && p->m_swallow) {
                p->m_swallow = 0;
            } else if (ev.button.button == SDL_BUTTON_LEFT) {
                p->m_released = 1;
            }
            break;
        case SDL_EVENT_FINGER_DOWN:
            touch_finger(p, &ev.tfinger, 0);
            break;
        case SDL_EVENT_FINGER_MOTION:
            touch_finger(p, &ev.tfinger, 1);
            break;
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            touch_finger(p, &ev.tfinger, 2);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            p->m_wheel += ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                          ? -ev.wheel.integer_y : ev.wheel.integer_y;
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (p->text_mode) {
                size_t n = strlen(ev.text.text);

                if (p->text_len + (int)n < (int)sizeof(p->text)) {
                    memcpy(p->text + p->text_len, ev.text.text, n);
                    p->text_len += (int)n;
                }
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            p->pad_last = 0;
            p->touch_last = 0;
            if (p->text_mode && !(ev.key.mod & SDL_KMOD_ALT) &&
                (ev.key.scancode == SDL_SCANCODE_BACKSPACE ||
                 ev.key.scancode == SDL_SCANCODE_RETURN ||
                 ev.key.scancode == SDL_SCANCODE_KP_ENTER)) {
                if (p->text_len + 1 < (int)sizeof(p->text)) {
                    p->text[p->text_len++] =
                        ev.key.scancode == SDL_SCANCODE_BACKSPACE ? '\b' : '\n';
                }
                break;
            }
            if (ev.key.repeat) {
                break;
            }
            if (!p->text_mode && p->cap_state != EIDOS_CAPTURE_PENDING && !key_held_back(p, (int)ev.key.scancode)) {
                ACC_HOOK(acc_key_event, (int)ev.key.scancode,
                           ((ev.key.mod & SDL_KMOD_SHIFT) != 0 ? ACC_MOD_SHIFT : 0u)
                             | ((ev.key.mod & SDL_KMOD_CTRL) != 0 ? ACC_MOD_CTRL : 0u)
                             | ((ev.key.mod & SDL_KMOD_ALT) != 0 ? ACC_MOD_ALT : 0u));
            }
            if (ev.key.scancode == SDL_SCANCODE_RETURN &&
                (ev.key.mod & SDL_KMOD_ALT)) {
                /* Alt+Enter: windowed <-> borderless.  The Return that
                 * did it is not a Start press. */
                p->swallow_sc = SDL_SCANCODE_RETURN;
                if (!eidos_settings_on_toggle(p)) {
                    (void)eidos_platform_set_display(
                        p, p->display_mode != EIDOS_DISPLAY_WINDOWED
                               ? EIDOS_DISPLAY_WINDOWED
                               : EIDOS_DISPLAY_BORDERLESS,
                        0, 0);
                }
            } else if (p->cap_state == EIDOS_CAPTURE_PENDING &&
                       ev.key.scancode != SDL_SCANCODE_F12) {
                if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
                    p->cap_state = EIDOS_CAPTURE_CANCELLED;
                } else {
                    p->cap.scancode = (int)ev.key.scancode;
                    p->cap_state = EIDOS_CAPTURE_KEY;
                }
            } else if (ev.key.scancode == SDL_SCANCODE_F12) {
                /* Escape does nothing here: a stray press closed the game.
                 * The window's close button quits. */
                p->shot_request = 1;
            }
            p->kb_tapped |= key_buttons(p, (int)ev.key.scancode);
            break;
        case SDL_EVENT_KEY_UP:
            if ((int)ev.key.scancode == p->swallow_sc) {
                p->swallow_sc = -1;
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            p->pad_owns_until = SDL_GetTicks() + PAD_OWNS_MS;
            if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
                break;
            }
            p->pad_last = 1;
            p->touch_last = 0;
            p->pad_type = (int)SDL_GetGamepadTypeForID(ev.gbutton.which);
            p->pad_tapped |= pad_buttons(p, ev.gbutton.which, EIDOS_PADBIND_BUTTON, ev.gbutton.button);
            if (p->cap_state == EIDOS_CAPTURE_PENDING) {
                p->cap.pad_kind = EIDOS_PADBIND_BUTTON;
                p->cap.pad_index = ev.gbutton.button;
                p->cap_state = EIDOS_CAPTURE_PAD;
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (ev.gaxis.value >= PAD_AXIS_THRESHOLD || ev.gaxis.value <= -PAD_AXIS_THRESHOLD) {
                p->pad_owns_until = SDL_GetTicks() + PAD_OWNS_MS;
                p->pad_tapped |= pad_buttons(p, ev.gaxis.which, ev.gaxis.value > 0 ? EIDOS_PADBIND_AXIS_POS
                                                                                  : EIDOS_PADBIND_AXIS_NEG, ev.gaxis.axis);
            }
            if (p->cap_state == EIDOS_CAPTURE_PENDING &&
                (ev.gaxis.value >= PAD_AXIS_THRESHOLD ||
                 ev.gaxis.value <= -PAD_AXIS_THRESHOLD)) {
                p->cap.pad_kind = ev.gaxis.value > 0 ? EIDOS_PADBIND_AXIS_POS
                                                     : EIDOS_PADBIND_AXIS_NEG;
                p->cap.pad_index = ev.gaxis.axis;
                p->cap_state = EIDOS_CAPTURE_PAD;
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            touch_free_drop(p);
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            p->refresh_hz = 0.0f;   /* the pacer reads the new rate */
            if (p->display_mode == EIDOS_DISPLAY_FULLSCREEN && p->full_on != 0) {
                /* moved to another display: SDL looks for the old one's size
                 * there, which could change its video mode */
                const SDL_DisplayMode *own = exclusive_mode(p, p->display_mode);

                if (own != NULL && own->displayID != p->full_on) {
                    p->full_on = own->displayID;
                    (void)SDL_SetWindowFullscreenMode(p->window, own);
                }
            }
            break;
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_EXPOSED:
            if ((ev.type == SDL_EVENT_WINDOW_MAXIMIZED ||
                 ev.type == SDL_EVENT_WINDOW_RESTORED) &&
                p->display_mode == EIDOS_DISPLAY_WINDOWED &&
                !(SDL_GetWindowFlags(p->window) & SDL_WINDOW_MINIMIZED)) {
                /* Remembered for the next run (a restore from minimized
                 * leaves the window as it was). */
                eidos_settings_on_maximize(
                    p, (SDL_GetWindowFlags(p->window) & SDL_WINDOW_MAXIMIZED) != 0);
            }
            if (ev.type == SDL_EVENT_WINDOW_RESIZED &&
                p->display_mode == EIDOS_DISPLAY_WINDOWED &&
                !(SDL_GetWindowFlags(p->window) &
                  (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED |
                   SDL_WINDOW_MAXIMIZED))) {
                /* A maximized size is the desktop's, not the player's: it is
                 * never remembered (it would reopen in the wrong shape). */
                int cw = 0, ch = 0;

                SDL_GetWindowSize(p->window, &cw, &ch);
                eidos_settings_on_resize(p, cw, ch);
            }
            if (p->presented &&
                (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                 ev.type == SDL_EVENT_WINDOW_EXPOSED)) {
                render(p);
            }
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (p->pad_subsystem) {
                pad_open(p, ev.gdevice.which);
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            pad_close(p, ev.gdevice.which);
            break;
        default:
            break;
        }
    }

    update_audio_focus(p);
    if (p->m_swallow && !eidos_embed_on() &&
        !(SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_MASK(SDL_BUTTON_LEFT))) {
        p->m_swallow = 0;               /* its release went elsewhere */
    }
    p->buttons_prev = p->buttons;
    p->pad_buttons = p->pad_flags = p->pad_ctl[0] = p->pad_ctl[1] = 0u;
    if (p->pad_gone) {
        p->pad_gone = p->between;       /* (told at the pump the game's tick reads) */
        p->pad_flags |= BW_PAD_GONE;
    }
    if (SDL_GetTicks() < p->pad_new) {
        p->pad_flags |= BW_PAD_NEW;
    }
    {
        const int was_held = p->fast_held;
        /* (a stick on its way back passes the values that count as pressed: only what was not held before is a press) */
        const u32 kb = read_keyboard(p) | p->kb_tapped, pd = read_pads(p) | (p->pad_tapped & ~p->pad_word);

        if (!p->between) {              /* (a press is held up to the pump whose keys the game's tick reads) */
            p->kb_tapped = p->pad_tapped = 0;
            p->pad_word = pd;
        }

        if (p->cap_state != EIDOS_CAPTURE_NONE) {
            p->pad_flags |= BW_PAD_GONE;        /* what is held is the press being bound */
            p->buttons = 0u;
            p->fast_held = 0;
        } else {
            /* fast forward's control is the port's own: out of the words before they are merged, so the game
             * and the interface never read it, and a pad in use does not hold its key back (one device at a
             * time is for the game's buttons: Tab with a stick held speeds up, as it always did) */
            p->fast_held = eidos_platform_fast_held(kb, pd) && fast_keys_free(p);
            p->pad_buttons = pd & ~EIDOS_PAD_OWN;
            if (ACC_ASK(acc_on)) {
                read_controls(p, p->pad_ctl);
            }
            p->pad_flags |= ((kb | pd) & EIDOS_PAD_SPEECH) != 0u ? BW_PAD_SPEECH : 0u;
            p->buttons = eidos_platform_merge_input(kb & ~EIDOS_PAD_OWN, pd & ~EIDOS_PAD_OWN, SDL_GetTicks(),
                                                    &p->pad_owns_until);
        }
        {
            /* the on-screen controller's fingers hold buttons as a pad's do */
            int i;

            p->touch_keys = 0;
            for (i = 0; i < EIDOS_TOUCH_FINGERS; i++) {
                if (p->finger[i].on == 2 && p->touch_pump - p->finger[i].down_at >= TOUCH_TAP_PUMPS) {
                    p->finger[i].on = 0;        /* a quick tap's least hold is over */
                    p->finger[i].keys = 0;
                }
                if (p->finger[i].on) {
                    p->touch_keys |= p->finger[i].keys;
                }
            }
            p->touch_pump += !p->between;   /* (a tap's least hold is in ticks) */
            if (g_world_asked != 0) {
                g_world_asked--;
            }
            if (p->cap_state == EIDOS_CAPTURE_NONE) {
                p->buttons |= p->touch_keys;
            }
        }
        if (g_fast_tapped) {
            /* the button ends fast forward whatever started it (a pad's toggle too), and starts it when it is off */
            g_fast_tapped = 0;
            g_fast_touch_on = !(p->fast_on || g_fast_touch_on);
            p->fast_on = 0;
        }
        p->fast_on = eidos_platform_fast_step(p->fast_on, p->fast_held, was_held,
                                              eidos_settings_get(EIDOS_OPT_FAST_MODE) == 1, g_fast_forward_locked);
        test_fast(p);
    }
    p->buttons_pressed = p->buttons & ~p->buttons_prev;
    read_stylus(p);

    /* The port's input layer takes it from here (sdk/input.h): it reaches
     * KEYINPUT, the ARM7's XY halfword and the touch panel at the next
     * frame boundary. */
    {
        BwInputState in;

        memset(&in, 0, sizeof(in));
        in.buttons = p->buttons;
        in.pad = p->pad_buttons;
        in.pad_flags = p->pad_flags;
        in.pad_ctl[0] = p->pad_ctl[0];
        in.pad_ctl[1] = p->pad_ctl[1];
        in.touch = p->touch_down;
        in.touch_x = p->touch_x;
        in.touch_y = p->touch_y;
        bw_input_set_host(&in);
    }
    eidos_settings_idle(p, (u32)SDL_GetTicks());
    return p->quit ? 0 : 1;
}

u32 eidos_platform_buttons(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->buttons;
}

u32 eidos_platform_buttons_pressed(const EidosPlatform *p)
{
    return p == NULL ? 0 : p->buttons_pressed;
}

int eidos_platform_take_screenshot_request(EidosPlatform *p)
{
    int req;

    if (p == NULL) {
        return 0;
    }
    req = p->shot_request;
    p->shot_request = 0;
    return req;
}

void eidos_platform_present(EidosPlatform *p, const u8 *top, const u8 *bottom)
{
    eidos_platform_present_n(p, top, bottom, 1);
}

int eidos_platform_frame_scale(const EidosPlatform *p)
{
    return p == NULL ? 1 : (p->tex_n[0] > p->tex_n[1] ? p->tex_n[0] : p->tex_n[1]);
}

/* The graphics device lost to a driver reset is made again before the next frame, and what is sent only when it
 * changes is sent once more.  When it cannot be made: a message, and the game stops as when its window is closed. */
static void gpu_recover(EidosPlatform *p)
{
    int rc;

    if (p->gl == NULL || p->quit || (rc = eidos_gpu_recover(p->gl)) == 0) {
        return;
    }
    if (rc > 0) {
        p->resend = 1;
        p->ui_gen_ok = p->ui_ov_ok = p->panel_gen_ok = 0;
        return;
    }
    p->quit = 1;
    fprintf(stderr, "eidos: the graphics device was lost and could not be made again: the game stops\n");
    if ((SDL_GetWindowFlags(p->window) & SDL_WINDOW_HIDDEN) == 0) {
        eidos_gpu_sdl_message(p->window, ui_tr("The graphics driver was reset and the game cannot go on. "
                                               "Your save file is untouched. Start the game again."));
    }
}

void eidos_platform_present_n(EidosPlatform *p, const u8 *top,
                              const u8 *bottom, int n)
{
    eidos_platform_present_nn(p, top, n, bottom, n);
}

void eidos_platform_present_nn(EidosPlatform *p, const u8 *top, int n_top,
                               const u8 *bottom, int n_bottom)
{
    const u8 *src[2];
    int nn[2];
    int i;

    if (g_mouse_read == 0) {
        g_edges_seen = 1;
    }
    if (p == NULL) {
        return;
    }
    src[0] = top;
    src[1] = bottom;
    nn[0] = n_top;
    nn[1] = n_bottom;
    if (p->gl != NULL) {
        /* the size the screens are shown at (phase 3 composes its 3D
         * screen at least that big) */
        EidosScreenPlacement pl;
        EidosViewport vp;
        int ow, oh;

        place(p, &pl);
        out_size(p, &ow, &oh);
        viewport(p, &pl, ow, oh, &vp);
        eidos_gpu_set_3d2d_shown(p->gl, vp.screen[0].w > vp.screen[1].w ? vp.screen[0].w : vp.screen[1].w,
                                vp.screen[0].h > vp.screen[1].h ? vp.screen[0].h : vp.screen[1].h);
    }
    for (i = 0; i < 2; i++) {
        size_t bytes;

        if (nn[i] < 1) {
            nn[i] = 1;
        }
        if (nn[i] > 32) {
            nn[i] = 32;
        }
        if (nn[i] != p->tex_n[i] && frame_alloc(p, i, nn[i]) != 0) {
            (void)frame_alloc(p, i, 1);
            return;
        }
        bytes = (size_t)SCREEN_W * (size_t)nn[i] * SCREEN_H * (size_t)nn[i] * 4u;
        if (src[i] != NULL) {
            memcpy(p->shadow[i], src[i], bytes);
        } else if (p->gl != NULL && p->gpu2d_frame[i] == NULL && p->presented && !p->resend) {
            continue;               /* not made this frame: nothing shows it */
        }
        if (p->gl != NULL) {
            /* a screen the GPU composed is in its texture already
             * (eidos_platform_gpu2d_show) */
            if (p->gpu2d_frame[i] == NULL || nn[i] != 1
                || eidos_gpu_2d_compose(p->gl, p->gpu2d_frame[i], NULL, i) != 0) {
                eidos_gpu_upload(p->gl, i, p->shadow[i], (int)SCREEN_W * nn[i],
                                (int)SCREEN_H * nn[i]);
            }
            p->gpu2d_frame[i] = NULL;
        } else {
            SDL_UpdateTexture(p->tex[i], NULL, p->shadow[i],
                              (int)SCREEN_W * nn[i] * 4);
        }
    }

    /*
     * The arrangement is the two screens and the run-status panel, so the
     * panel's space is part of the window's shape: a panel that appears
     * (or goes away) changes the arrangement, and the window takes the
     * new shape at the same area, the way a layout change does.
     */
    {
        EidosScreenPlacement pl;

        place(p, &pl);
        if (pl.width != p->arr_w || pl.height != p->arr_h) {
            p->arr_w = pl.width;
            p->arr_h = pl.height;
            reshape_window(p);
        }
    }

    p->presented = 1;
    p->resend = 0;
    render(p);
    gpu_recover(p);
}

int eidos_platform_gpu3d(const EidosPlatform *p)
{
    return p != NULL && p->gl != NULL && eidos_gpu_has3d(p->gl);
}

int eidos_platform_presents_ui(const EidosPlatform *p)
{
    return p != NULL && p->gl != NULL;
}

int eidos_platform_read3d_1x(EidosPlatform *p, const struct G3dSnapshot *snap,
                             u8 *out, int async)
{
    if (!eidos_platform_gpu3d(p)) {
        return -1;
    }
    return eidos_gpu_read3d_1x(p->gl, snap, out, async);
}

static int picture_draw(void *ctx, const G3dSnapshot *s, int w, int h, u8 *out)
{
    return eidos_gpu_picture3d((EidosGpu *)ctx, s, w, h, out);
}

static void picture_end(void *ctx)
{
    eidos_gpu_picture_end((EidosGpu *)ctx);
}

void eidos_platform_pictures(EidosPlatform *p)
{
    if (eidos_platform_gpu3d(p)) {
        const G3dPictureTo to = { picture_draw, picture_end, p->gl };

        g3d_picture_frame(&to);
    }
}

void eidos_platform_set_3d_zero(EidosPlatform *p, const u8 *zero)
{
    if (eidos_platform_gpu3d(p)) {
        eidos_gpu_set_3d_zero(p->gl, zero, (int)SCREEN_W, (int)SCREEN_H);
    }
}

int eidos_platform_world_wide_bg(EidosPlatform *p)
{
    return p != NULL && world_active(p) && p->ui_view.wide_bg != 0;
}

void eidos_platform_set_3d_side(EidosPlatform *p, const u8 *side)
{
    if (eidos_platform_gpu3d(p)) {
        eidos_gpu_set_3d_side(p->gl, side, (int)SCREEN_W, (int)SCREEN_H);
    }
}

int eidos_platform_gpu2d(EidosPlatform *p, const struct G2dGpuFrame *f, u8 *readback)
{
    if (p == NULL || p->gl == NULL) {
        return -1;
    }
    return eidos_gpu_2d_compose(p->gl, f, readback, -1);
}

int eidos_platform_gpu2d_ready(EidosPlatform *p)
{
    return p != NULL && p->gl != NULL && eidos_gpu_2d_ready(p->gl);
}

int eidos_platform_gpu2d_pixels(EidosPlatform *p, int screen, u8 *out)
{
    if (p == NULL || p->gl == NULL || out == NULL) {
        return -1;
    }
    return eidos_gpu_2d_pixels(p->gl, screen, out);
}

int eidos_platform_gpu2d_show(EidosPlatform *p, const struct G2dGpuFrame *f, int screen)
{
    if (p == NULL || p->gl == NULL || screen < 0 || screen > 1) {
        return -1;
    }
    /* composed when the screen is presented, with the pixels it stands in
     * for (eidos_platform_present_nn) */
    p->gpu2d_frame[screen] = f;
    return 0;
}

/* The 3D for screen `screen` at n times the DS size, or at the window's
 * shape and size for the one-screen world.  0 on success. */
static int render_3d_for(EidosPlatform *p, int screen, const struct G3dSnapshot *snap, int n)
{
    int rw, rh;

    n = n < 1 ? 1 : n > 20 ? 20 : n;
    rw = (int)SCREEN_W * n;
    rh = (int)SCREEN_H * n;
    /* The world view: this screen's 3D is rendered at the window's
     * shape and size, one to one with what is shown. */
    p->screen3d = screen;
    if (world_active(p) && screen == world_screen(p)) {
        int ow, oh;

        world_size(p, &ow, &oh);
        if (p->ui_view.ds_only == 1) {
            /* the DS's own frame: the 3D is the DS rectangle's size */
            EidosWorldGeometry wg;

            eidos_world_geometry(ow, oh, p->ui_view.zoom, &wg);
            ow = wg.ds.w;
            oh = wg.ds.h;
        }
        if (ow > 0 && oh > 0 && ow <= 8192 && oh <= 8192) {
            int cap = rows_3d_for(snap);

            rw = ow;
            rh = oh;
            if (cap > 0 && rh > cap) {
                /* fewer rows, the same shape: the world stretches it */
                rw = (int)(((long)rw * cap + rh / 2) / rh);
                rh = cap;
            }
        }
    }
#if defined(__vita__)
    {
        /* (eidos_gl_vita_before_3d goes by this picture's state, not the last's) */
        int ow, oh;

        out_size(p, &ow, &oh);
        one_state(p, ow, oh);
    }
#endif
    return eidos_gpu_render3d(p->gl, snap, rw, rh);
}

int eidos_platform_set_3d(EidosPlatform *p, int screen, const u8 *behind,
                          const struct G3dSnapshot *snap, int n, int bmode,
                          float bfac, int dilate)
{
    if (!eidos_platform_gpu3d(p)) {
        return -1;
    }
    if (screen < 0 || behind == NULL || snap == NULL) {
        eidos_gpu_set_3d(p->gl, -1, NULL, 0, 0, 0, 0.f, 0);
        return 0;
    }
    if (render_3d_for(p, screen, snap, n) != 0) {
        eidos_gpu_set_3d(p->gl, -1, NULL, 0, 0, 0, 0.f, 0);
        return -1;
    }
    eidos_gpu_set_3d(p->gl, screen, behind, (int)SCREEN_W, (int)SCREEN_H, bmode,
                    bfac, dilate);
    return 0;
}

int eidos_platform_set_3d_from2d(EidosPlatform *p, int screen, const struct G3dSnapshot *snap, int n,
                                 int bmode, float bfac, int only)
{
    if (!eidos_platform_gpu3d(p) || snap == NULL || screen < 0 || screen > 1) {
        return -1;
    }
    if (render_3d_for(p, screen, snap, n) != 0) {
        eidos_gpu_set_3d(p->gl, -1, NULL, 0, 0, 0, 0.f, 0);
        return -1;
    }
    eidos_gpu_set_3d_from2d(p->gl, screen, bmode, bfac, only);
    return 0;
}

void eidos_platform_set_world_backdrop(EidosPlatform *p, u32 rgb)
{
    if (p != NULL && p->gl != NULL) {
        eidos_gpu_set_world_backdrop(p->gl, rgb);
    }
}

void eidos_platform_set_screen_fill(EidosPlatform *p, int screen, u32 level)
{
    if (p != NULL && p->gl != NULL) {
        eidos_gpu_set_screen_fill(p->gl, screen, level);
    }
}

int eidos_platform_set_3d2d(EidosPlatform *p, int screen, const struct G3dSnapshot *snap, int n)
{
    if (!eidos_platform_gpu3d(p) || snap == NULL || screen < 0 || screen > 1) {
        return -1;
    }
    n = n < 1 ? 1 : n > 20 ? 20 : n;
    if (eidos_gpu_render3d(p->gl, snap, (int)SCREEN_W * n, (int)SCREEN_H * n) != 0) {
        eidos_gpu_set_3d2d(p->gl, -1);
        return -1;
    }
    eidos_gpu_set_3d2d(p->gl, screen);
    return 0;
}

/* ------------------------------------------------------------------ */
/* The one-screen layout                                               */
/* ------------------------------------------------------------------ */

int eidos_platform_layout(const EidosPlatform *p)
{
    return p == NULL ? EIDOS_LAYOUT_STACKED : p->layout;
}

void eidos_platform_set_view(EidosPlatform *p, const struct EidosUiView *v)
{
    if (p == NULL) {
        return;
    }
    if (v == NULL) {
        memset(&p->ui_view, 0, sizeof(p->ui_view));
        p->ui_view.zoom = 1.0f;
    } else {
        p->ui_view = *v;
        if (p->ui_view.zoom <= 0.0f) {
            p->ui_view.zoom = 1.0f;
        }
    }
}

#if defined(__vita__)
extern int eidos_vita_canvas_y0, eidos_vita_canvas_y1;      /* plat_gl.c: the rows of the canvas that changed */
#endif

void eidos_platform_set_ui_canvas(EidosPlatform *p, const struct EidosUiCanvas *c)
{
    if (p == NULL || p->gl == NULL) {
        return;
    }
    p->ui_canvas = NULL;
    if (p->layout != EIDOS_LAYOUT_ONE || c == NULL || c->rgba == NULL ||
        c->w <= 0 || c->h <= 0 || c->k <= 0) {
        eidos_gpu_one_canvas(p->gl, 0, NULL, 0, 0, NULL);
        p->ui_cw = p->ui_ch = p->ui_ck = 0;
        return;
    }
    {
        SDL_Rect r;
        const u8 *up = NULL;

        /* the whole window: backgrounds fill it, and the interface keeps
         * what is read or touched inside the safe area itself
         * (EidosUiFrame's safe_*) */
        r.x = 0;
        r.y = 0;
        r.w = c->w * c->k;
        r.h = c->h * c->k;
#if defined(__vita__)
        {
            const int part = p->ui_gen_ok && p->ui_gen == c->from && p->ui_cw == c->w && p->ui_ch == c->h;

            eidos_vita_canvas_y0 = part ? c->y0 : 0;
            eidos_vita_canvas_y1 = part ? c->y1 : c->h;
        }
#endif
        if (!p->ui_gen_ok || p->ui_gen != c->generation || p->ui_cw != c->w ||
            p->ui_ch != c->h || p->ui_csub != ui_canvas_sub(c)) {
            up = c->rgba;                       /* only when it changed */
            p->ui_gen = c->generation;
            p->ui_gen_ok = 1;
        }
        p->ui_cw = c->w;
        p->ui_ch = c->h;
        p->ui_ck = c->k;
        p->ui_csub = ui_canvas_sub(c);
        p->ui_canvas = c;
        eidos_gpu_one_canvas(p->gl, 0, up, ui_canvas_pw(c), ui_canvas_ph(c), &r);
    }
}

void eidos_platform_set_ui_over(EidosPlatform *p, const struct EidosUiCanvas *c)
{
    SDL_Rect r;
    const u8 *up = NULL;

    if (p == NULL || p->gl == NULL) {
        return;
    }
    if (p->layout != EIDOS_LAYOUT_ONE || c == NULL || c->rgba == NULL ||
        c->w <= 0 || c->h <= 0 || c->k <= 0) {
        eidos_gpu_one_canvas(p->gl, 1, NULL, 0, 0, NULL);
        return;
    }
    r.x = 0;
    r.y = 0;
    r.w = c->w * c->k;
    r.h = c->h * c->k;
    if (!p->ui_ov_ok || p->ui_ov_gen != c->generation || p->ui_ov_w != c->w || p->ui_ov_h != c->h) {
        up = c->rgba;                           /* only when it changed */
        p->ui_ov_gen = c->generation;
        p->ui_ov_ok = 1;
    }
    p->ui_ov_w = c->w;
    p->ui_ov_h = c->h;
    eidos_gpu_one_canvas(p->gl, 1, up, ui_canvas_pw(c), ui_canvas_ph(c), &r);
}

int eidos_platform_world_active(const EidosPlatform *p)
{
    return world_active(p);
}

/* Whether the interface covers the whole window with opaque pixels. */
static int canvas_covers(const EidosPlatform *p)
{
    const EidosUiCanvas *c = p->ui_canvas;
    int ow = 0, oh = 0;

    if (c == NULL || c->rgba == NULL) {
        return 0;
    }
    out_size(p, &ow, &oh);
    if (c->w * c->k < ow || c->h * c->k < oh) {
        return 0;
    }
    return ui_all_opaque(c->rgba, (size_t)ui_canvas_pw(c) * (size_t)ui_canvas_ph(c));
}

int eidos_platform_world_needs(const EidosPlatform *p, int only3d_screen)
{
    const EidosUiView *v;

    if (!world_active(p)) {
        return 3;
    }
    v = &p->ui_view;
    if (v->follow_3d) {
        return 3;
    }
    if (v->hold_world || (v->hide_2d && (only3d_screen == (v->world_screen & 1) || canvas_covers(p)))) {
        return 0;
    }
    return 1 << (v->world_screen & 1);
}

int eidos_platform_world_2d_hidden(const EidosPlatform *p, int screen)
{
    return world_active(p) && p->ui_view.hide_2d != 0 && (p->ui_view.follow_3d || screen == p->ui_view.world_screen);
}

void eidos_platform_view_scale(const EidosPlatform *p, s32 *kx, s32 *ky)
{
    EidosWorldGeometry wg;
    int ow = 0, oh = 0;

    wg.kx = wg.ky = 4096;
    if (world_active(p) && p->ui_view.ds_only != 1 && !p->ui_view.stretch) {
        world_size(p, &ow, &oh);
        eidos_world_geometry(ow, oh, p->ui_view.zoom, &wg);
    }
    if (kx != NULL) {
        *kx = wg.kx;
    }
    if (ky != NULL) {
        *ky = wg.ky;
    }
}

int eidos_platform_mouse(const EidosPlatform *p, struct EidosUiMouse *m)
{
    int mx = 0, my = 0, ww = 0, wh = 0, ow = 0, oh = 0;
    float fx = 0.0f, fy = 0.0f;
    SDL_MouseButtonFlags buttons;

    if (m == NULL) {
        return 0;
    }
    memset(m, 0, sizeof(*m));
    m->x = m->y = -1;
    if (p == NULL || p->window == NULL) {
        return 0;
    }
    g_edges_seen = 1;
    g_mouse_read = MOUSE_READ_STEPS;
    if (p->ui_f.on || p->ui_f.pressed || p->ui_f.released) {
        /* the second finger, while the first walks or holds the on-screen controller */
        m->x = p->ui_f.x;
        m->y = p->ui_f.y;
        m->down = p->ui_f.on != 0;
        m->pressed = p->ui_f.pressed;
        m->released = p->ui_f.released;
        m->touch = 1;
        return 1;
    }
    m->pressed = p->m_pressed;
    m->released = p->m_released;
    m->right_pressed = p->m_rpressed;
    m->wheel = p->m_wheel;
    m->touch = p->touch_last && !p->pad_last;
    buttons = eidos_embed_on() ? (SDL_MouseButtonFlags)eidos_embed_mouse(&fx, &fy) : SDL_GetMouseState(&fx, &fy);
    if (g_script_mouse.on != 0) {
        fx = (float)g_script_mouse.x;
        fy = (float)g_script_mouse.y;
        buttons = g_script_mouse.on != 2 ? SDL_BUTTON_MASK(SDL_BUTTON_LEFT) : 0;
    }
    mx = (int)fx;
    my = (int)fy;
    m->down = (buttons & SDL_BUTTON_MASK(SDL_BUTTON_LEFT)) != 0;
    if (p->m_swallow) {
        /* a finger on the on-screen controller: no press, nothing lit */
        m->down = 0;
        return 0;
    }
    if (!eidos_embed_on() && g_script_mouse.on == 0 && SDL_GetMouseFocus() != p->window) {
        return 0;
    }
    SDL_GetWindowSize(p->window, &ww, &wh);
    out_size(p, &ow, &oh);
    if (ww > 0 && wh > 0 && ow > 0 && oh > 0) {
        mx = (int)((s64)mx * ow / ww);
        my = (int)((s64)my * oh / wh);
    }
    if (mx >= 0 && my >= 0 && mx < (ow > 0 ? ow : ww) &&
        my < (oh > 0 ? oh : wh)) {
        m->x = mx;
        m->y = my;
    }
    return 1;
}

/* For checks only: EIDOS_PAD_FAMILY=N (padglyph.h UI_PAD_*) plays a pad of
 * that family in use, whatever is plugged in (the theme review app's
 * console views: the Switch's, the Steam Deck's, the Vita's buttons). */
static int forced_pad_family(void)
{
    const char *s = getenv("EIDOS_PAD_FAMILY");

    return s != NULL && s[0] >= '0' && s[0] <= '7' && s[1] == '\0' ? s[0] - '0' : -1;
}

int eidos_platform_pad_last(const EidosPlatform *p)
{
    if (forced_pad_family() >= 0) {
        return 1;
    }
    return p != NULL && p->pad_last;
}

/* A short, readable name for a key (the arrows as arrows). */
static const char *key_short_name(int sc)
{
    switch (sc) {
    case SDL_SCANCODE_UP:        return "\xE2\x86\x91";
    case SDL_SCANCODE_DOWN:      return "\xE2\x86\x93";
    case SDL_SCANCODE_LEFT:      return "\xE2\x86\x90";
    case SDL_SCANCODE_RIGHT:     return "\xE2\x86\x92";
    case SDL_SCANCODE_RETURN:    return "Enter";
    case SDL_SCANCODE_BACKSPACE: return "Bksp";
    case SDL_SCANCODE_RSHIFT:    return "RShift";
    case SDL_SCANCODE_LSHIFT:    return "Shift";
    case SDL_SCANCODE_SPACE:     return "Space";
    case SDL_SCANCODE_ESCAPE:    return "Esc";
    case SDL_SCANCODE_TAB:       return "Tab";
    default:                     return SDL_GetScancodeName((SDL_Scancode)sc);
    }
}

/* A pad control (EIDOS_PADBIND_*) as its glyph's number (engine/ui/
 * padglyph.h: SDL's button order, then the triggers and the left stick's
 * directions); -1 for a control with no glyph. */
static int pad_control(int kind, int index)
{
    if (kind == EIDOS_PADBIND_BUTTON) {
        return index >= 0 && index <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? index : -1;
    }
    switch (index) {
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:  return kind == EIDOS_PADBIND_AXIS_POS ? 15 : -1;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return kind == EIDOS_PADBIND_AXIS_POS ? 16 : -1;
    case SDL_GAMEPAD_AXIS_LEFTY:         return kind == EIDOS_PADBIND_AXIS_NEG ? 17 : 18;
    case SDL_GAMEPAD_AXIS_LEFTX:         return kind == EIDOS_PADBIND_AXIS_NEG ? 19 : 20;
    default:                             return -1;
    }
}

void eidos_platform_key_names(const EidosPlatform *p, const char *names[12])
{
    /* the pad: each DS button's first bound control, as a glyph token
     * (kit.h UI_PAD_TOKEN) */
    static char tok[12][3];
    u32 b, i;

    for (b = 0; b < 12; b++) {
        names[b] = NULL;
        if (p == NULL) {
            continue;
        }
        if (p->touch_last && !p->pad_last) {
            continue;               /* touch: the DS's letters (A, B, X...) */
        }
        if (p->pad_last) {
            for (i = 0; i < p->padmap_count; i++) {
                EidosPadBinding pb = pad_binding_for(p, &p->padmap[i], p->pad_type);
                int ctl = pad_control(pb.kind, pb.index);

                if (p->padmap[i].button == (1u << b) && ctl >= 0) {
                    tok[b][0] = '\x1F';
                    tok[b][1] = (char)('A' + ctl);
                    tok[b][2] = '\0';
                    names[b] = tok[b];
                    break;
                }
            }
            continue;
        }
        for (i = 0; i < p->keymap_count; i++) {
            if (p->keymap[i].button == (1u << b) && p->keymap[i].scancode > 0) {
                names[b] = key_short_name(p->keymap[i].scancode);
                break;
            }
        }
    }
}

/* The family of icons for the pad in use (engine/ui/padglyph.h UI_PAD_*),
 * from the type SDL reports; Xbox One for a pad SDL cannot place. */
int eidos_platform_pad_family(const EidosPlatform *p)
{
    if (forced_pad_family() >= 0) {
        return forced_pad_family();
    }
    switch (p != NULL ? p->pad_type : SDL_GAMEPAD_TYPE_UNKNOWN) {
    case SDL_GAMEPAD_TYPE_XBOX360:                    return 0;
    case SDL_GAMEPAD_TYPE_PS3:                        return 2;
    case SDL_GAMEPAD_TYPE_PS4:                        return 3;
    case SDL_GAMEPAD_TYPE_PS5:                        return 4;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return 5;
    case SDL_GAMEPAD_TYPE_GAMECUBE:                   return 6;
    /* SDL_GAMEPAD_TYPE_STEAM, the type after GameCube from SDL 3.4.x on;
     * named by its place, as Homebrew's SDL (the macOS CI) has no such
     * name yet and there it is the count, which no pad reports */
    case SDL_GAMEPAD_TYPE_GAMECUBE + 1:               return 7;
    default:                                         return 1;
    }
}

void eidos_platform_text_mode(EidosPlatform *p, int on)
{
    if (p == NULL || (on != 0) == p->text_mode) {
        return;
    }
    p->text_mode = on != 0;
    p->text_len = 0;
#if !defined(__vita__)
    /* (on the Vita SDL opens the system's keyboard here: a dialog vitaGL is
     * not told to draw, so nobody sees it, and it keeps the buttons from the
     * game while it is open.  The game's own keys type there.) */
    if (on) {
        SDL_StartTextInput(p->window);
    } else {
        SDL_StopTextInput(p->window);
    }
#endif
}

int eidos_platform_take_text(EidosPlatform *p, char *out, int cap)
{
    int n;

    if (p == NULL || out == NULL || cap <= 0) {
        return 0;
    }
    n = p->text_len < cap - 1 ? p->text_len : cap - 1;
    memcpy(out, p->text, (size_t)n);
    out[n] = '\0';
    p->text_len = 0;
    return n;
}

void eidos_platform_window_size(const EidosPlatform *p, int *w, int *h)
{
    int ow = 0, oh = 0;

    if (p != NULL) {
        out_size(p, &ow, &oh);
    }
    if (w != NULL) {
        *w = ow;
    }
    if (h != NULL) {
        *h = oh;
    }
}

/*
 * The part of the window the interface may use, in the window's pixels: the
 * system's safe area (SDL_GetWindowSafeArea: a phone's notch, its rounded
 * corners, the home indicator), less EIDOS_EDGE_MARGIN percent of the width
 * on each side where a phone's screen curves (the Android host sets it).
 * The game's picture still fills the whole window; only the bars, hints and
 * panels keep inside this.  The whole window on a desktop.
 */
void eidos_platform_safe_area(const EidosPlatform *p, int *x, int *y, int *w, int *h)
{
    int ow = 0, oh = 0, ww = 0, wh = 0, m = 0;
    SDL_Rect r;
    const char *edge = getenv("EIDOS_EDGE_MARGIN");

    if (p != NULL) {
        out_size(p, &ow, &oh);
    }
    *x = 0;
    *y = 0;
    *w = ow;
    *h = oh;
    if (p == NULL || p->window == NULL || ow <= 0 || oh <= 0) {
        return;
    }
    if (SDL_GetWindowSafeArea(p->window, &r) && SDL_GetWindowSize(p->window, &ww, &wh) && ww > 0 && wh > 0
        && r.w > 0 && r.h > 0 && (r.w < ww || r.h < wh)) {
        *x = r.x * ow / ww;
        *y = r.y * oh / wh;
        *w = r.w * ow / ww;
        *h = r.h * oh / wh;
    }
    {
        /* For checks only: EIDOS_SAFE_AREA="L T R B" (window pixels the
         * system covers on each side), a phone's notch and corners on a
         * desktop window (the theme review app's phone views). */
        const char *sa = getenv("EIDOS_SAFE_AREA");
        int l, t, rr, b;

        if (sa != NULL && sscanf(sa, "%d %d %d %d", &l, &t, &rr, &b) == 4 && l >= 0 && t >= 0 && rr >= 0 && b >= 0
            && l + rr < ow && t + b < oh) {
            *x = l;
            *y = t;
            *w = ow - l - rr;
            *h = oh - t - b;
        }
    }
    if (edge != NULL) {
        m = ow * atoi(edge) / 100;
        if (m > 0 && *w > 4 * m) {
            if (*x < m) {
                *w -= m - *x;
                *x = m;
            }
            if (*x + *w > ow - m) {
                *w = ow - m - *x;
            }
        }
    }
}

int eidos_platform_capture_hires(EidosPlatform *p, const u8 *a2d,
                                 const u8 *behind,
                                 const struct G3dSnapshot *snap, int n,
                                 int blend, int eva, int evb, const u8 *b1x)
{
    if (!eidos_platform_gpu3d(p)) {
        return -1;
    }
    if (n < 1) {
        n = 1;
    }
    if (n > 20) {
        n = 20;
    }
    return eidos_gpu_capture(p->gl, a2d, behind, snap, n, blend, eva, evb, b1x);
}

void eidos_platform_show_capture(EidosPlatform *p, int screen, int bmode,
                                 float bfac)
{
    if (p != NULL && p->gl != NULL) {
        eidos_gpu_show_capture(p->gl, screen, bmode, bfac);
    }
}

void eidos_platform_capture_begin(EidosPlatform *p)
{
    if (p != NULL) {
        memset(&p->cap, 0, sizeof(p->cap));
        p->cap_state = EIDOS_CAPTURE_PENDING;
    }
}

void eidos_platform_capture_cancel(EidosPlatform *p)
{
    if (p != NULL) {
        p->cap_state = EIDOS_CAPTURE_NONE;
    }
}

int eidos_platform_capture_poll(EidosPlatform *p, EidosCaptured *out)
{
    int st;

    if (p == NULL) {
        return EIDOS_CAPTURE_NONE;
    }
    st = p->cap_state;
    if ((st == EIDOS_CAPTURE_KEY || st == EIDOS_CAPTURE_PAD) && out != NULL) {
        *out = p->cap;
    }
    if (st != EIDOS_CAPTURE_PENDING) {
        p->cap_state = EIDOS_CAPTURE_NONE;
    }
    return st;
}

/* A test's key of the PC's keyboard (the UI script's `pckey`): the key's down and up events, put in SDL's own
 * queue, so the event pump takes them as it takes a real key (a rebind's capture, F12, Alt+Enter).  The keyboard's
 * held state is SDL's and does not change: such a key never holds a game button.  "Shift+H" is H with Shift
 * held, "Ctrl+H" with Ctrl.  0, or -1 for an unknown name. */
int eidos_platform_test_key(EidosPlatform *p, const char *name)
{
    const int shift = name != NULL && strncmp(name, "Shift+", 6) == 0, ctrl = name != NULL && strncmp(name, "Ctrl+", 5) == 0;
    SDL_Scancode sc = name != NULL ? SDL_GetScancodeFromName(name + (shift ? 6 : ctrl ? 5 : 0)) : SDL_SCANCODE_UNKNOWN;
    SDL_Event ev;

    if (p == NULL || sc == SDL_SCANCODE_UNKNOWN) {
        return -1;
    }
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.scancode = sc;
    ev.key.mod = shift ? SDL_KMOD_LSHIFT : ctrl ? SDL_KMOD_LCTRL : SDL_KMOD_NONE;
    ev.key.down = true;
    (void)SDL_PushEvent(&ev);
    ev.type = SDL_EVENT_KEY_UP;
    ev.key.down = false;
    (void)SDL_PushEvent(&ev);
    return 0;
}

void eidos_platform_shot_size(const EidosPlatform *p, u32 *w, u32 *h)
{
    EidosScreenPlacement pl;
    EidosRect area;

    if (p == NULL) {
        return;
    }
    place(p, &pl);
    /* The screens, not the arrangement: the screenshot is the DS's screens
     * and the run-status panel's strip is not part of them. */
    screens_rect(&pl.screen[0], &pl.screen[1], &area);
    if (w != NULL) {
        *w = (u32)area.w * (u32)eidos_platform_frame_scale(p);
    }
    if (h != NULL) {
        *h = (u32)area.h * (u32)eidos_platform_frame_scale(p);
    }
}

/*
 * The screenshot is composed from the port's own last-uploaded buffers, not
 * read back out of the renderer: a read-back is driver-dependent (and under
 * the dummy video driver there is nothing to read back at all), while the
 * shadow copies are exactly what the engine produced.  RGB24 is chosen so
 * SDL_SaveBMP writes a plain 24-bit bottom-up BMP that a test can parse with
 * no BMP library.
 */
/* The screenshot as the window shows it, the picture's rectangle only: the
 * GPU path composes the picture on the GPU, so the CPU-side copies are not it
 * (a GPU 3D layer is a placeholder colour there). */
static int screenshot_gl(EidosPlatform *p, const char *path)
{
    EidosViewport vp;
    SDL_Rect rects[2];
    SDL_Surface *surf;
    u8 *rgb, *crop;
    EidosRect area;
    int ow, oh, i, cw, ch, cx, cy, rc;

    out_size(p, &ow, &oh);
    eidos_platform_viewport(p, &vp);
    for (i = 0; i < 2; i++) {
        rects[i].x = vp.screen[i].x;
        rects[i].y = vp.screen[i].y;
        rects[i].w = vp.screen[i].w;
        rects[i].h = vp.screen[i].h;
    }
    one_state(p, ow, oh);
    rgb = (u8 *)malloc((size_t)ow * (size_t)oh * 3u);
    if (rgb == NULL || eidos_gpu_grab(p->gl, ow, oh, rects, rgb) != 0) {
        free(rgb);
        return -1;
    }
    /*
     * The crop is the DS's screens, not the whole arrangement: the
     * run-status panel's strip is beside them (or below them) and is not
     * part of a screenshot of the screens.
     */
    screens_rect(&vp.screen[0], &vp.screen[1], &area);
    if (p->layout == EIDOS_LAYOUT_ONE) {
        /* The one-screen layout's picture is the whole window. */
        area.x = area.y = 0;
        area.w = ow;
        area.h = oh;
    }
    cx = area.x < 0 ? 0 : area.x;
    cy = area.y < 0 ? 0 : area.y;
    cw = area.w;
    ch = area.h;
    if (cx + cw > ow) {
        cw = ow - cx;
    }
    if (cy + ch > oh) {
        ch = oh - cy;
    }
    if (cw <= 0 || ch <= 0) {
        free(rgb);
        return -1;
    }
    crop = (u8 *)malloc((size_t)cw * (size_t)ch * 3u);
    if (crop == NULL) {
        free(rgb);
        return -1;
    }
    for (i = 0; i < ch; i++) {
        memcpy(crop + (size_t)i * (size_t)cw * 3u,
               rgb + ((size_t)(cy + i) * (size_t)ow + (size_t)cx) * 3u,
               (size_t)cw * 3u);
    }
    free(rgb);
    surf = SDL_CreateSurfaceFrom(cw, ch, SDL_PIXELFORMAT_RGB24, crop, cw * 3);
    if (surf == NULL) {
        free(crop);
        return -1;
    }
    rc = SDL_SaveBMP(surf, path);
    SDL_DestroySurface(surf);
    free(crop);
    return rc ? 0 : -1;
}

int eidos_platform_screenshot(EidosPlatform *p, const char *path)
{
    SDL_Surface *surf;
    u8 *pixels;
    u32 w, h, x, y, i;
    size_t pitch;
    int rc;
    EidosScreenPlacement pl;

    if (p == NULL || path == NULL) {
        return -1;
    }
    if (p->gl != NULL && p->presented) {
        return screenshot_gl(p, path);
    }
    eidos_platform_shot_size(p, &w, &h);
    pitch = (size_t)w * 3u;
    pixels = (u8 *)calloc((size_t)h, pitch);
    if (pixels == NULL) {
        return -1;
    }

    place(p, &pl);
    {
        EidosRect area;

        /* The screens' own area: the panel's strip is not in the picture. */
        screens_rect(&pl.screen[0], &pl.screen[1], &area);
        for (i = 0; i < 2; i++) {
            /* The picture is as large as the larger screen; a screen kept at a
             * smaller multiple is repeated up to it. */
            u32 nn = (u32)eidos_platform_frame_scale(p);
            u32 own = (u32)p->tex_n[i], sw = SCREEN_W * nn, sh = SCREEN_H * nn;
            u32 ox = (u32)(pl.screen[i].x - area.x) * nn;
            u32 oy = (u32)(pl.screen[i].y - area.y) * nn;

            for (y = 0; y < sh; y++) {
                const u8 *s = p->shadow[i] +
                              (size_t)(y * own / nn) * SCREEN_W * own * 4u;
                u8 *d = pixels + (size_t)(oy + y) * pitch + (size_t)ox * 3u;
                for (x = 0; x < sw; x++) {
                    const u8 *q = s + (size_t)(x * own / nn) * 4u;

                    d[x * 3 + 0] = q[0];
                    d[x * 3 + 1] = q[1];
                    d[x * 3 + 2] = q[2];
                }
            }
        }
    }

    surf = SDL_CreateSurfaceFrom((int)w, (int)h, SDL_PIXELFORMAT_RGB24, pixels,
                                 (int)pitch);
    if (surf == NULL) {
        fprintf(stderr, "eidos: surface for the screenshot failed: %s\n",
                SDL_GetError());
        free(pixels);
        return -1;
    }
    rc = SDL_SaveBMP(surf, path);
    SDL_DestroySurface(surf);
    free(pixels);
    if (!rc) {
        fprintf(stderr, "eidos: SDL_SaveBMP(%s) failed: %s\n", path,
                SDL_GetError());
        return -1;
    }
    return 0;
}

int eidos_platform_open_url(const char *url)
{
    return SDL_OpenURL(url) ? 0 : -1;
}
