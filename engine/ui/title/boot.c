/*
 * engine/ui/title/boot.c -- the company logos, the copyright, the opening, and the
 * professor's questions.
 */

#include "title.h"
#include "game_addr.h"

extern void *bw_dsref_ov088_d_0209DF9C TT_WEAK;     /* intro cutscene ProcData */
extern int bw_overlay_is_loaded(u32 id) TT_WEAK;

static int boot_match(void)
{
    TtProc *p = root_proc();

    /* the professor's words at the game's own size */
    if (title_intro_cmd_work() != NULL) {
        eidos_ui_want_ds_scale();
    }

    if (p == NULL || title_scene(NULL) != TT_SCENE_NONE) {
        return 0;
    }
    if (p->overlayId == 0xFFFFFFFFu) {
        /* The cutscene after the professor's intro (the Unova flyover, the
         * season card, the walk to the house) runs as a main-program proc
         * before any field map exists, so no field recipe takes it.  That
         * proc is the game's main one for the whole game, so the cutscene
         * is told by what is not there yet: no field map (GameSystem
         * fieldMap +0x20) and no battle (overlay 94).  Otherwise every
         * gap between two of the game's screens would come here. */
        void *const *c = &bw_dsref_ov088_d_0209DF9C != NULL ? &bw_dsref_ov088_d_0209DF9C : NULL;
        void *gs = ui_game_system();

        static int field_seen;

        if (gs != NULL && *(u32 *)((u8 *)gs + 0x20) != 0u) {
            field_seen = 1;
        }
        /* the cutscene comes once, before the first field of a run: once a
         * field has been up, an app that closed it (the Bag, the trainer
         * card) is not the cutscene */
        if (field_seen) {
            return 0;
        }
        if (bw_overlay_is_loaded != NULL && bw_overlay_is_loaded(94)) {
            return 0;
        }
        return addr_is(p->data, c, GA_PROC_MAIN);
    }
    return p->overlayId == 88 || p->overlayId == 179;
}

/* ------------------------------------------------------------------ */
/* The professor's intro: its choices                                  */
/* ------------------------------------------------------------------ */

/*
 * The intro (overlay 204) runs on the new-game proc's own ProcSys
 * (NewGameIntroWork procSys 0x30, ov088/startmenu_types.h); its proc's
 * work is the IntroGraphicWork (cmdWork 0x14).  IntroCmdWork
 * (ov204/intro_types.h): msg 0x18, commands 0x20 (8 IntroCommand
 * pointers, tag at 0x00), slots 0x40 (12 bytes each).  IntroMsgWork
 * (ov204/intro_msg.c): the menu's BmpMenuList 0x24, its window 0x38.
 */

extern int ov204_INTRO_CMD_CmdAnimMode(char *p, u32 *q) TT_WEAK;
extern void *bw_dsref_ov204_gIntroCmdCommandTable TT_WEAK;
typedef void (*TtDataFn)(void);
extern TtDataFn bw_ovl_code_entry(u32 value) TT_WEAK;
extern int ov088_STARTMENU_NewGameIntroMain(void *proc, int *seq, void *procWork, void *work) TT_WEAK;
extern int ov204_INTRO_GRAPHIC_Main(int a, int b, int c, void *p) TT_WEAK;

/* A code word of the game's data is `fn`: the host function itself (a
 * pointer the loader relocated) or a DS address that resolves to it. */
static int code_is(u32 word, const void *fn)
{
    if (fn == NULL || word == 0u) {
        return 0;
    }
    if ((uintptr_t)word == (uintptr_t)fn) {
        return 1;
    }
    return bw_ovl_code_entry != NULL && (const void *)bw_ovl_code_entry(word) == fn;
}

/* The proc runs `main` (its ProcData: init, main, end). */
static int proc_runs(const TtProc *p, const void *main)
{
    return p != NULL && p->data != NULL && code_is(((const u32 *)p->data)[1], main);
}

u8 *title_intro_cmd_work(void)
{
    TtProc *p = root_proc(), *child;
    u8 *ngw, *sys, *gw;

    if (p == NULL || p->overlayId != 88 || p->work == NULL
        || !proc_runs(p, (const void *)ov088_STARTMENU_NewGameIntroMain)) {
        return NULL;
    }
    ngw = (u8 *)p->work;
    sys = *(u8 **)(ngw + 0x30);
    child = sys != NULL ? *(TtProc **)(sys + 0x08) : NULL;
    if (child == NULL || child->work == NULL || !proc_runs(child, (const void *)ov204_INTRO_GRAPHIC_Main)) {
        return NULL;
    }
    gw = (u8 *)child->work;
    return *(u8 **)(gw + 0x14);
}

/* The gender choice's state words (INTRO_CMD_CmdAnimMode: step, choice 0
 * boy 1 girl), or NULL when it is not running. */
static u32 *intro_gender(u8 *cmd)
{
    u32 *table;
    int i;

    if (cmd == NULL || ov204_INTRO_CMD_CmdAnimMode == NULL
        || &bw_dsref_ov204_gIntroCmdCommandTable == NULL
        || bw_dsref_ov204_gIntroCmdCommandTable == NULL) {
        return NULL;
    }
    table = (u32 *)bw_dsref_ov204_gIntroCmdCommandTable;
    for (i = 0; i < 8; i++) {
        const u32 *q = *(const u32 **)(cmd + 0x20 + 4 * i);

        if (q != NULL && q[0] < 0x40u
            && code_is(table[q[0]], (const void *)ov204_INTRO_CMD_CmdAnimMode)) {
            return (u32 *)(cmd + 0x40 + 12 * i);
        }
    }
    return NULL;
}

/* The boy or girl choice's step and choice (0 boy, 1 girl), or NULL. */
const u32 *title_intro_gender(void)
{
    return intro_gender(title_intro_cmd_work());
}

/*
 * The intro's choices by touch.  Returns 1 when a choice is up (the tap is
 * not A then).  The professor's yes/no and name lists are the game's own
 * BmpMenuList: the shared choice list (engine/ui/choice_list.h).  The boy
 * and the girl stand on the left and the right of the screen: a tap on the
 * one not chosen moves the game's choice there (LEFT or RIGHT, so the game
 * turns them as for the keys), a tap on the chosen one is A.  A tap
 * anywhere else does nothing.
 */

extern void g2d_hw_hide_main_bgs(u32 mask) TT_WEAK;

/*
 * The professor's words as the interface's narration box (engine/ui/
 * textbox.c): the intro's message window (IntroMsgWork textWin 0x1C) at
 * its place, the game's own window and its menu window left out of the
 * screen.  Returns 1 while the intro runs.
 */
static int intro_text(EidosUiCtx *c)
{
    u8 *cmd = title_intro_cmd_work(), *msg;
    const u8 *tw, *mw;
    float sc = (float)c->canvas->h / 192.0f;
    float ox = ((float)c->canvas->w - 256.0f * sc) * 0.5f;
    u32 hide = 0;

    if (cmd == NULL || (msg = *(u8 **)(cmd + 0x18)) == NULL) {
        return 0;
    }
    tw = *(const u8 **)(msg + 0x1C);
    mw = *(const u8 **)(msg + 0x38);
    if (tw != NULL && (*(const u16 *)tw & 0x7FFFu) == 0x7FB2u) {
        int gw = (int)((float)((tw[5] + 2) * 8) * sc);
        int x = (int)(ox + (float)((tw[3] - 1) * 8) * sc);
        int y = (int)((float)((tw[4] - 1) * 8) * sc);

        if (y + tw[6] * 8 + 10 > c->canvas->h - 4) {
            y = c->canvas->h - 4 - (tw[6] * 8 + 10);
        }
        ui_textbox_draw(c, UI_TEXTBOX_NARRATION, x, y, gw, tw, -1, -1);
        if (tw[2] < 4) hide |= 1u << tw[2];
    }
    if (mw != NULL && (*(const u16 *)mw & 0x7FFFu) == 0x7FB2u && mw[2] < 4) {
        hide |= 1u << mw[2];
    }
    if (g2d_hw_hide_main_bgs != NULL) {
        g2d_hw_hide_main_bgs(hide);
    }
    return 1;
}

static int intro_choices(EidosUiCtx *c, const EidosUiFrame *in)
{
    u8 *cmd = title_intro_cmd_work(), *msg;
    u32 *g;
    float sc = (float)c->canvas->h / 192.0f;
    float ox = ((float)c->canvas->w - 256.0f * sc) * 0.5f;

    if (cmd == NULL) {
        ui_choice_list_idle();
        return 0;
    }
    msg = *(u8 **)(cmd + 0x18);
    if (msg != NULL && *(void **)(msg + 0x24) != NULL && *(void **)(msg + 0x38) != NULL) {
        if (ui_choice_list(c, in, *(void **)(msg + 0x24), *(void **)(msg + 0x38), ox, 0.0f, sc, UI_CHOICE_WHITE)) {
            if (eidos_ui_right_click()) {
                eidos_ui_press(BW_KEY_B, 2);
            }
            return 1;
        }
    }
    ui_choice_list_idle();
    g = intro_gender(cmd);
    if (g != NULL && (g[0] == 1u || g[0] == 4u)) {
        int side;
        EidosUiRect r;

        for (side = 0; side < 2; side++) {
            r.x = (int)(ox + (float)(side * 128) * sc);
            r.y = 0;
            r.w = (int)(128.0f * sc);
            r.h = (int)(144.0f * sc);       /* above the message box */
            if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) && g[0] == 1u) {
                if ((u32)side == g[1]) {
                    eidos_ui_press(BW_KEY_A, 2);
                } else {
                    eidos_ui_press(side == 0 ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
                }
            }
        }
        return 1;
    }
    return 0;
}

static void boot_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    /* The title program's scenes, the new-game intro among them, are drawn
     * for the DS's frame (banners that run off its edges, sprites placed
     * for its shape): no widened 3D, nothing outside the DS rectangle.  The
     * opening cinematic and the flyover after the intro are 3D scenes and
     * fill the window. */
    {
        TtProc *p = root_proc();

        view->ds_only = p != NULL && p->overlayId == 88;
    }
    /* the logos, the opening and the new game's intro are on the upper screen */
    view->world_screen = 0;
    /* Touch and A.  Before the title (the logos, the copyright) and in the
     * opening cinematic, A and a tap skip as START does.  After it (the
     * professor's intro, the cutscene after it), a tap is A: the game's
     * text waits for A, and a touch screen has no A to press. */
    {
        TtProc *p = root_proc();
        static u32 last;
        const u32 seen = eidos_ui_keys_seen(&last);
        int skip = !g_title_passed || (p != NULL && p->overlayId == 179);
        EidosUiRect all = { 0, 0, c->canvas->w, c->canvas->h };

        if (!skip) {
            (void)intro_text(c);
        }
        if (!skip && intro_choices(c, in)) {
            /* a choice is up: the taps go to it (intro_choices) */
        } else if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
            eidos_ui_press(skip ? BW_KEY_START : BW_KEY_A, 2);
        } else if (skip && (seen & BW_KEY_A) != 0u) {
            eidos_ui_press(BW_KEY_START, 2);
        }
    }
}

const EidosUiRecipe title_recipe_boot = { "boot", boot_match, boot_run, NULL, 0 };
