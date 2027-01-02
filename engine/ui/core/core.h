/*
 * engine/ui/core/core.h -- what the files of engine/ui/core/ share.
 *
 * The interface's engine: each frame it finds the recipe whose screen the
 * game runs, gives it the player's input and draws it over the game's
 * picture (../ui.h).  frame.c runs it.
 *
 * Immediate mode
 * --------------
 *
 * A recipe draws its interface every frame and asks for each control's hit
 * region while it draws it (eidos_ui_hit).  The answer comes from this
 * frame's mouse: over the region is a hover; a click is a press that started
 * over the region and ended over it.  Nothing is remembered between frames
 * but the point where the button went down, so a recipe whose controls move
 * (a list that scrolls) never sees a click land on the wrong row.
 *
 * Input to the game
 * -----------------
 *
 * A tap is the input layer's script stylus (sdk/input.h): the game sees the
 * stylus at the position from the next frame, for as many frames as asked.
 * A button is the input layer's injection: ORed into the player's own keys,
 * so the player's keyboard and pad are never disturbed.
 */

#ifndef EIDOS_ENGINE_UI_CORE_H
#define EIDOS_ENGINE_UI_CORE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../ui.h"
#include "../game_mem.h"
#include "../game_state.h"
#include "../kit.h"
#include "../popup.h"
#include "../theme.h"
#include "../ui_lang.h"
#include "dsmem.h"
#include "input.h"
#include "../textbox.h"
#include "settings.h"
#include "platform.h"
#include "overlay.h"
#include "move_anims.h"

#define GAP_FRAMES 75

/* The game takes its own menu down a frame or two after its state moves
 * on (a YES / NO, a battle's command menu): a view that stops hiding the
 * game's 2D keeps it hidden this many frames more, so that menu does not
 * flash between the recipe's interface and the next picture. */
#define HIDE_TAIL_FRAMES 3

#define KEY_REPEAT_WAIT 16

#define KEY_REPEAT_STEP 4

/* The app on top of the game system's proc stack is ending (Proc.seq 3,
 * PROCSYS_StepProc's end step): it is closing, not changing screens inside
 * itself (the Pokedex's splash to its list fades the same way). */

static inline int app_ending(void)
{
    const void *cur = ui_game_proc();

    return cur != NULL && rd32(cur, PROC_SEQ) == PROC_SEQ_END;
}

extern void POKE_TOOL_SetupPartyParam(void *pp, u16 species, u16 level, u64 otId) __attribute__((weak));

extern void POKE_TOOL_SetupPartyParamEx(void *pp, u16 species, u16 level, u64 otId, u32 ivs, u64 personality)
    __attribute__((weak));

/* A debug Pokemon set up as the game's POKE_TOOL_SetupPartyParam does it,
 * shiny when `shiny` (a trailing "s": "493.17s", "386s"): its personality's two
 * halves and the trainer id's two halves xor to below 8 (arm9 poke_tool.c,
 * POKE_TOOL_IsShinyOtIdPersonality). */
static inline void debug_setup_mon(void *pp, u16 species, u16 level, u32 otId, int shiny)
{
    u32 lo = (0x2B5Du * (u32)species + level) & 0xFFFFu;

    if (shiny && POKE_TOOL_SetupPartyParamEx != NULL) {
        u32 hi = lo ^ (otId >> 16) ^ (otId & 0xFFFFu);

        POKE_TOOL_SetupPartyParamEx(pp, species, level, otId, 0xFFFFFFFFu, (u64)(hi << 16 | lo));
        return;
    }
    POKE_TOOL_SetupPartyParam(pp, species, level, otId);
}

#define DEBUG_PARAM_FORM 0x6Fu          /* the form                             */
#define DEBUG_PARAM_OT_NAME 0x8Eu       /* the first trainer's name             */

#define SAVE_NOTICE_FRAMES 480u

/* ------------------------------------------------------------------ */
/* The style chooser's preview: the real game                          */
/* ------------------------------------------------------------------ */

enum { TRY_XMENU, TRY_PARTY, TRY_BAG, TRY_BATTLE, TRY_SCREENS };

/* The game-thread calls: one producer (the frame thread), one consumer (the
 * game's thread), so two indexes are enough. */
#define GAME_CALLS 16

#define MODAL_FADE_FRAMES 90

/* frame.c */
const char *ui_getenv(const char *name);
void ui_getenv_forget(void);     /* a test script changed a switch */
extern int g_ui_enabled;
extern EidosUiCanvas g_ui_canvas;
extern EidosUiCtx g_ui_ctx;
extern const char *g_ui_scene;
extern int g_ui_mx, g_ui_my, g_ui_down, g_ui_pressed, g_ui_released, g_ui_wheel;
extern int g_ui_mouse_live, g_ui_last_mx, g_ui_last_my;
extern int g_ui_down_x, g_ui_down_y;
extern int g_ui_down_wx, g_ui_down_wy;
extern int g_ui_right;
extern int g_ui_want_text, g_ui_text_wanted;
extern int g_ui_want_objs, g_ui_objs_wanted;
extern int g_ui_want_3d, g_ui_3d_wanted;
extern u32 g_ui_keys_prev, g_ui_keys_now, g_ui_keys_edge, g_ui_take;
extern u32 g_ui_take_last;
extern u32 g_ui_tap_keys, g_ui_tapped_keys;
extern int g_ui_k;

/* input.c */
extern u32 g_ui_tap_end;
extern u32 g_ui_b_frame;
extern int g_ui_wx, g_ui_wy;
extern int g_ui_touch;
void ui_touch_scroll_update(void);
void ui_screens_done(const EidosUiView *view);
void ui_frame_none(void);        /* (frame.c) the last frame's input is gone: eidos_ui_frame_in gives NULL */

/* motion.c */
extern u8 *g_ui_prev;
extern int g_ui_prev_w, g_ui_prev_h;
extern u8 *g_ui_fade_from;
extern u8 *g_ui_before;
extern int g_ui_before_w, g_ui_before_h;
extern int g_ui_before_k;
extern const void *g_ui_shown;
extern int g_ui_fade_w, g_ui_fade_h, g_ui_fade_left;
extern int g_ui_world_foot;       /* ui_page_world_foot: this frame's row, or -1 */
/* The canvas columns the world goes left for that edge on a canvas of w x h dots, the player at (x, y) of the DS's screen
 * (x from its middle), `dot` rows to a dot of the figure. */
int ui_world_left(const int edge[4], int w, int h, float x, float y, float dot);
extern int g_ui_world_right[4];   /* ui_page_world_right: this frame's edge, y0 x0 y1 x1; y1 < 0: none */
extern u32 g_ui_scene_frames;
extern u32 g_ui_intent_left;
u32 ui_game_darkness(void);
extern int g_ui_leaving;
extern u32 g_ui_leave_frame;
extern int g_ui_before_shown;
int ui_before_due(void);
int ui_leave_picture(EidosUiView *view);
extern int g_ui_own_reveal;
extern int g_ui_no_hold;
extern u32 g_ui_fallback_run;
void ui_fallback_note(void);
void ui_leave_check(EidosUiView *view);
void ui_history_step(const void *r);
void ui_fade_start(void);
void ui_black_under(EidosUiCanvas *cv);
void ui_fade_apply(EidosUiCanvas *cv);
void ui_ring_apply(EidosUiCtx *c);
void ui_keep_prev(EidosUiCanvas *cv);

/* notices.c */
extern u32 g_ui_sound[4];
extern volatile int g_ui_sound_n;
extern volatile u32 g_ui_cry;
void ui_save_failing_notice(EidosUiCtx *c);
extern int g_ui_speed;
extern int g_ui_badge_kn;
#define UI_SPEED_NONE (-2)              /* g_ui_st_speed: no badge asked for */
extern int g_ui_st_speed;
extern const u8 *g_ui_st_card;
void ui_speed_note(EidosUiCtx *c, const char *scene);
void ui_speed_button_input(void);
void ui_speed_button_keep(void);
int ui_speed_shown(const char *scene);
void ui_steady_over(const EidosUiFrame *in, EidosUiCanvas *cv);

/* preview.c */
extern int g_ui_try;
extern int g_ui_try_goal;
extern int g_ui_try_moving;
extern int g_ui_try_battle;
extern volatile u32 g_ui_try_game_frames;
extern const char *g_ui_try_what;
void ui_try_overlay(EidosUiCtx *c);
void ui_try_frame(EidosUiCtx *c);

/* debug_game.c */
int ui_debug_when(const char *env);
void ui_debug_a_until(u32 frame);
void ui_debug_spare(void);
void ui_debug_held(void);
void ui_debug_party(void);
void ui_debug_warp(void);
/* A script's `debug go`: counts up, and each switch that acts once acts again. */
extern u32 g_ui_debug_round;
void ui_debug_warp_to(u32 zone, int x, int height, int z);
void ui_debug_event(int flag, u32 id, u32 value);
void ui_debug_gimmick(u32 id, u32 word, u32 value);
void ui_debug_beacons(void);
void ui_debug_cutin(void);
void ui_debug_where(void);
void ui_event_log(void);
void ui_debug_script(void);
void ui_debug_shop(void);
void ui_debug_open(void);
void ui_debug_ltrade(void);
void ui_live_objects_log(void);
void ui_debug_seek(u32 frame);
void ui_debug_move(u32 frame);

/* ui_debug_battle.c */
void ui_debug_preview(void);
void ui_debug_battle(void);
void ui_battle_only_watch(void);
void ui_battle_only(void);
int eidos_ui_battle_only(void);

/* script.c */
extern char g_ui_us_type[128];
void ui_read_mouse(const EidosUiFrame *in);

#endif /* EIDOS_ENGINE_UI_CORE_H */
