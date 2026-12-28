/*
 * engine/ui/title/title.c -- the title screen, and which of its scenes runs.
 */

#include "title.h"
#include "../theme_pages.h"
#include "game_addr.h"

/* ------------------------------------------------------------------ */
/* The game's data                                                     */
/* ------------------------------------------------------------------ */

/* the global proc system: a variable of the game's own since aletheia
 * af30cc5499 defines it, the image's word through its pointer before */

extern void *bw_dsref_ov088_d_021BD574 TT_WEAK;     /* title ProcData      */
extern void *bw_dsref_ov088_d_021BD66C TT_WEAK;     /* menu ProcData       */
#define TT_SCENE_TITLE  1
#define SM_STATE_SCROLL 6

int title_scene(TtProc **out)
{
    TtProc *p = root_proc();
    void *const *t = &bw_dsref_ov088_d_021BD574 != NULL ? &bw_dsref_ov088_d_021BD574 : NULL;
    void *const *m = &bw_dsref_ov088_d_021BD66C != NULL ? &bw_dsref_ov088_d_021BD66C : NULL;

    if (p == NULL || p->overlayId != 88) {
        return TT_SCENE_NONE;
    }
    if (out != NULL) {
        *out = p;
    }
    if (addr_is(p->data, t, GA_OV088_PROC_TITLE)) {
        return TT_SCENE_TITLE;
    }
    if (addr_is(p->data, m, GA_OV088_PROC_MENU)) {
        return TT_SCENE_MENU;
    }
    return TT_SCENE_NONE;
}

/* ------------------------------------------------------------------ */
/* The title screen                                                    */
/* ------------------------------------------------------------------ */

static int title_match(void)
{
    return title_scene(NULL) == TT_SCENE_TITLE;
}

/*
 * The title by the game's own state (the game's startmenu.c, TitleDemoWork).
 * The logo is the sub engine's BG3 and fades with that engine's master
 * brightness (FADE_Start's); PRESS START is the title's one sprite on the sub
 * engine, which blinks by its own animation and goes off with the OBJ plane
 * when START is pressed or the attract view begins.
 */
#define TD_STATE 0x00u          /* TitleDemoWork.state: the sprite is there from 2 (the parts are made in 1) */
#define TD_STATE_MADE 2u
#define TD_STATE_LAST 6u        /* ... to 6 (7 deletes them, the actor's pointer stays) */
#define TD_ACTOR 0x58u          /* TitleDemoWork.sprites.actor */

extern u16 CLACT_GetActorAnimIndex(void *actor) TT_WEAK;

/* How bright the logo is now against itself at full, 0 to 255: each of its
 * 5-bit channels through the 6-bit stage and the master brightness, as the
 * DS shows it. */
static int title_logo_level(void)
{
    static long hist[32];
    static u32 gen = 0xFFFFFFFFu;
    u32 mb = bw_io_read16(0x0400106Cu), mode = (mb >> 14) & 3u, f = mb & 0x1Fu, c;
    long cur = 0, ref = 0;

    if (g_title_logo_have != 1) {
        return 255;
    }
    if (gen != eidos_ui_data_generation()) {
        int x, y;

        gen = eidos_ui_data_generation();
        memset(hist, 0, sizeof hist);
        for (y = 0; y < LOGO_H; y += 2) {
            for (x = 0; x < LOGO_W; x += 2) {
                const u8 *q = g_title_logo_px + ((size_t)y * LOGO_W + (size_t)x) * 4;

                if (q[3] != 0) {
                    hist[((u32)q[0] * 31u + 127u) / 255u]++;
                    hist[((u32)q[1] * 31u + 127u) / 255u]++;
                    hist[((u32)q[2] * 31u + 127u) / 255u]++;
                }
            }
        }
    }
    if ((bw_io_read32(0x04001000u) & 0x0800u) == 0u) {
        return 0;                       /* the logo's layer is off */
    }
    if (f > 16u) {
        f = 16u;
    }
    for (c = 0; c < 32u; c++) {
        u32 c6 = c != 0u ? c * 2u + 1u : 0u, v = c * 255u / 31u;

        ref += hist[c] * (long)v;
        if (f != 0u && mode == 1u) {
            v = (c6 + (((63u - c6) * f) >> 4)) * 255u / 63u;
        } else if (f != 0u && mode == 2u) {
            v = (c6 - ((c6 * f) >> 4)) * 255u / 63u;
        }
        cur += hist[c] * (long)v;
    }
    if (ref <= 0) {
        return 255;
    }
    cur = cur * 255 / ref;
    return cur > 255 ? 255 : (int)cur;
}

/* PRESS START's sprite shows its lit picture (its animation's second one). */
static int title_sprite_lit(void)
{
    TtProc *p = NULL;
    void *actor;
    u32 state;

    if (title_scene(&p) != TT_SCENE_TITLE || p->work == NULL || CLACT_GetActorAnimIndex == NULL) {
        return 0;
    }
    state = rd8(p->work, TD_STATE);
    if (state < TD_STATE_MADE || state > TD_STATE_LAST) {
        return 0;
    }
    actor = rdp(p->work, TD_ACTOR);
    return actor != NULL && CLACT_GetActorAnimIndex(actor) == 1u;
}

/*
 * The title as the game's screen shows it this frame.  The state read here is
 * the one the game is at; the screen shows it later: the brightness and the
 * layers a frame on, the sprite three (its animation steps, its OBJ is written,
 * the frame is shown).
 */
static int g_lit[4], g_logo_now, g_logo_shown, g_obj_now, g_obj_shown, g_flash_now, g_flash_shown;

static void title_step(void)
{
    u32 mb = bw_io_read16(0x0400106Cu);

    g_lit[3] = g_lit[2];
    g_lit[2] = g_lit[1];
    g_lit[1] = g_lit[0];
    g_lit[0] = title_sprite_lit();
    g_logo_shown = g_logo_now;
    g_logo_now = title_logo_level();
    g_obj_shown = g_obj_now;
    g_obj_now = (bw_io_read32(0x04001000u) & 0x1000u) != 0u;
    g_flash_shown = g_flash_now;
    /* the cut to the attract view: a fade from white, while even black is as bright as the prompt (200 of 255) */
    g_flash_now = ((mb >> 14) & 3u) == 1u && ((63u * (mb & 0x1Fu)) >> 4) * 255u / 63u > 200u;
}

/* PRESS START is on the game's screen, or under the attract view's flash. */
static int title_press_start(void)
{
    return (g_lit[3] && g_obj_shown) || g_flash_now || g_flash_shown;
}

static int g_title_seen;        /* frames since the title began            */
int g_title_passed;      /* the title has been up this run           */
static int g_ps_last;           /* frame + 1 when the game's PRESS START last showed */
static int g_ps_ref = -1;       /* the frame it last came on */
static int g_ps_prev;
static int g_started;           /* START was pressed: the prompt holds still */
static u32 g_started_at;

static void title_reset(void)
{
    g_ps_last = 0;
    g_ps_ref = -1;
    g_ps_prev = 0;
    g_lit[0] = g_lit[1] = g_lit[2] = g_lit[3] = 0;
    g_logo_now = g_logo_shown = g_obj_now = g_obj_shown = g_flash_now = g_flash_shown = 0;
    g_started = 0;
    g_title_seen = 0;
}

struct TitleSceneSeen g_title_scene_seen;

static void title_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    EidosUiCanvas *cv = c->canvas;
    int W = cv->w, H = cv->h, m, lw, y, vis, hh;
    static const char *const hints[] = { "START", "Start" };
    static const u32 keys[] = { BW_KEY_START };
    EidosUiRect all;
    char *dbg;

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = title_zoom(in);
    view->blur = 0;
    view->hide_2d = 1;
    if (UI_THEME_PAGE(title_menu)) {
        view->keep_world = 1;           /* the menu's page stands before it */
        g_title_scene_seen.frame = in->frame;
        g_title_scene_seen.w = in->win_w;
        g_title_scene_seen.h = in->win_h;
        g_title_scene_seen.seen = 1;
    }
    g_title_seen++;
    g_title_passed = 1;

    title_step();

    /* the logo, faded as the game fades it */
    title_logo_load();
    m = ui_clamp(W / 28, 6, 22);
    lw = ui_clamp(W * 30 / 100, 100, 200);
    title_logo_draw(c, m, m, lw, g_logo_shown);

    /* PRESS START: the game's blink (visible 64 frames, hidden 32) while the
     * game shows it; after the attract swap it does not, and the same rhythm
     * goes on from the last time it came on */
    vis = title_press_start();
    if (vis > 0 && g_ps_prev <= 0) {
        g_ps_ref = (int)in->frame;
    }
    g_ps_prev = vis;
    if (vis > 0) {
        g_ps_last = (int)in->frame + 1;
    }
    {
        static u32 last;
        int on;

        if ((eidos_ui_keys_seen(&last) & (BW_KEY_START | BW_KEY_A)) != 0u) {
            g_started = 1;
            g_started_at = in->frame;
        }
        if (g_started && in->frame - g_started_at > 180u) {
            g_started = 0;      /* the title stayed: the press was too early */
        }
        if (g_started) {
            on = 1;             /* pressed: no more blinking on the way out */
        } else if (g_ps_last > 0 && (int)in->frame + 1 - g_ps_last < 40) {
            on = vis > 0;
        } else if (g_ps_ref >= 0) {
            on = (((int)in->frame - g_ps_ref) % 96 + 96) % 96 < 64;
        } else {
            on = 1;
        }

        if (on) {
            const char *s = ui_tr("PRESS START");
            int tw = ui_text_w(s, UI_FONT_LARGE), pw = tw + 36, ph = 26;
            int px = (W - pw) / 2, themed;

            hh = 17;
            y = H - hh - ph - ui_clamp(H / 10, 8, 30);
            themed = ui_box(c, "press-start", px, y, pw, ph, &ui_look_press_start);
            if (!themed) {
                /* the bar's top follows the cut corner, a pixel inside it
                 * (the panel's inside starts where column + row >= 8) */
                int bx;

                for (bx = 3; bx < 5; bx++) {
                    int top = 9 - bx > 3 ? 9 - bx : 3;

                    ui_fill(c, px + bx, y + top, 1, ph - 3 - top, UI_CYAN, 255);
                }
            }
            ui_text(c, px + (pw - tw) / 2, y + ui_text_y(ph, UI_FONT_LARGE), s,
                    UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        }
    }
    /* the credit, bottom left (dark ink on White's light floor) */
    if (tt_white()) {
        ui_text(c, 6, H - ui_bar_h(c) - 11, ui_tr("Developed by GAME FREAK inc."), UI_RAW(0x303038u),
                (s32)UI_RAW(0xF4F4F4u), UI_FONT_SMALL, 1);
    } else {
        ui_text(c, 6, H - ui_bar_h(c) - 11, ui_tr("Developed by GAME FREAK inc."), UI_LIGHT, 0x202020u,
                UI_FONT_SMALL, 1);
    }

    /* click anywhere is START */
    all.x = 0;
    all.y = 0;
    all.w = W;
    all.h = H - ui_bar_h(c);
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_START, 2);
        g_started = 1;
        g_started_at = in->frame;
    }
    ui_fill(c, 0, H - ui_bar_h(c), W, ui_bar_h(c), UI_BODY2, 255);   /* the 3D carries its own credit */
    ui_hints(c, H - ui_bar_h(c), W, hints, 1, keys);
    dbg = getenv("EIDOS_TITLE_DEBUG");
    if (dbg != NULL && ((in->frame % 30) == 0 || dbg[0] == '2')) {
        fprintf(stderr, "title: frame %u ws %d press start %d logo %d\n", in->frame,
                view->world_screen, vis, g_logo_shown);
    }
}

static const EidosUiRecipe recipe_title = {
    "title", title_match, title_run, title_reset, 0
};

const EidosUiRecipe *const ui_recipes_title[] = { &recipe_title, &title_recipe_menu };
const u32 ui_recipes_title_count = 2;

/* the boot stack's other screens: a group of its own, the last one, so the
 * new-game intro's name entry (the input group) comes first */
const EidosUiRecipe *const ui_recipes_boot[] = { &title_recipe_boot };
const u32 ui_recipes_boot_count = 1;
