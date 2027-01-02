/*
 * engine/ui/core/motion.c -- changes of scene: fades, the screens held while the game
 * loads, the ring under a click.
 */

#include "core.h"

/* ------------------------------------------------------------------ */
/* Motion: scene changes and clicks                                    */
/* ------------------------------------------------------------------ */

/*
 * Every change of scene crossfades: the last picture of the old scene
 * fades out over the first frames of the new one while the new one fades
 * in and settles from a few pixels below.  A click leaves a short ring
 * where it landed.  Both are done here, on the finished canvas, so every
 * recipe gets them without drawing anything.
 */
#define FADE_FRAMES   10
#define SLIDE_PIXELS  0
#define RING_FRAMES   10

/* (Their sizes are in the buffer's pixels: a fine canvas has several a canvas pixel, EidosUiCanvas.sub.) */
u8 *g_ui_prev;               /* the last frame's canvas               */
int g_ui_prev_w, g_ui_prev_h;
u8 *g_ui_fade_from;          /* the old scene's last picture          */
u8 *g_ui_before;             /* the scene before this one, its last
                                    picture: what an app goes back to       */
int g_ui_before_w, g_ui_before_h;
int g_ui_before_k;           /* the scale it was drawn at              */
static int g_prev_k;             /* the scale of g_ui_prev                    */
/* The scenes under the one on show, oldest first, each with its last picture
 * at its own size and scale (g_ui_before is the last one's).  An app's own
 * screens (the box's summary and bag) go on top and come off when the app is
 * back: the box then closes to the field, not to the bag it showed last.  The
 * pictures are never resized: a scene drawn at scale 3 and shrunk to another
 * scene's canvas and back lost rows of its letters. */
#define HIST_MAX 6
static struct {
    const void *scene;
    u8 *px;
    int w, h, k;
} g_hist[HIST_MAX];
static int g_nhist;
const void *g_ui_shown;      /* the last scene a recipe drew          */
int g_ui_fade_w, g_ui_fade_h, g_ui_fade_left;
static int g_ring_x = -1, g_ring_y, g_ring_age;
u32 g_ui_scene_frames;       /* frames since the scene began          */

static int g_intent_kind, g_intent_arg;
u32 g_ui_intent_left;

void eidos_ui_set_intent(int kind, int arg, u32 frames)
{
    g_intent_kind = kind;
    g_intent_arg = arg;
    g_ui_intent_left = frames;
}

int eidos_ui_take_intent(int kind, int *arg)
{
    if (g_ui_intent_left == 0 || g_intent_kind != kind) {
        return 0;
    }
    if (arg != NULL) {
        *arg = g_intent_arg;
    }
    g_ui_intent_left = 0;
    return 1;
}

void eidos_ui_take_keys(u32 mask)
{
    g_ui_take |= mask & BW_KEY_GAME;
}

u32 eidos_ui_keys_pressed(void)
{
    return g_ui_keys_edge & (g_ui_take_last | g_ui_tapped_keys);
}

u32 eidos_ui_keys_seen(u32 *last)
{
    const u32 now = bw_input_frame_number(), before = *last;

    *last = now;
    return now - before <= 1u ? g_ui_keys_edge : 0u;
}

/*
 * How dark the game has faded the screens (0..16): the master brightness
 * going down, or the darken effect (BLDCNT, BLDY), on either engine.
 */
static int g_lower_only;         /* this frame's view: lower screen alone */

u32 ui_game_darkness(void)
{
    u32 e, best = 0;
    /* POWCNT1 bit 15: the main engine is on the upper screen */
    u32 lower = (bw_io_read16(0x04000304u) & 0x8000u) ? 1u : 0u;

    for (e = 0; e < 2; e++) {
        u32 base = e == 0 ? 0x04000000u : 0x04001000u;

        if (g_lower_only && e != lower) {
            continue;               /* the upper screen is off on purpose */
        }
        u32 mb = bw_io_read16(base + 0x6Cu), f = 0;

        if (((mb >> 14) & 3u) == 2u) {
            f = mb & 0x1Fu;
        } else if (((bw_io_read16(base + 0x50u) >> 6) & 3u) == 3u) {
            f = bw_io_read16(base + 0x54u) & 0x1Fu;
        }
        if (f > 16u) {
            f = 16u;
        }
        if (f > best) {
            best = f;
        }
    }
    return best;
}

/*
 * An app over the world closes with the game's fade to black, then the
 * field loads.  Once a modal scene starts to fade out, its last picture
 * stands over the blurred world until the next scene is up, which then
 * crossfades from it: the window never goes empty in between.
 */
int g_ui_leaving;
/* An app that closes may open the next at once (the party list, the
 * summary to forget a move, the list again): for the first frames of a
 * close its own last picture stays, and the scene it goes back to (the
 * menu) shows only once that long has passed with no new app. */
u32 g_ui_leave_frame;
int g_ui_before_shown;          /* the scene before is on show */
#define LEAVE_OWN_FRAMES 30u
void eidos_ui_hold_canvas(void);
static void app_state(u32 *ov, u32 *seq, u32 *child_ov, u32 *child_seq);

/* The overlay of the game's top process while the world is on show with no
 * app over it (the field's): when the top process is that one again after
 * an app closed, no other app is opening. */
static u32 g_world_ov = 0xFFFFFFFFu;

static int back_in_world(void)
{
    u32 ov, sq, cov, csq;

    app_state(&ov, &sq, &cov, &csq);
    return g_world_ov != 0xFFFFFFFFu && ov == g_world_ov && cov == 0xFFFFFFFFu;
}

/* While an app closes: its own last picture for the first frames, then the
 * scene it goes back to (crossfading to it once).  Returns whether the
 * scene before is the one on show. */
int ui_before_due(void)
{
    return (bw_input_frame_number() - g_ui_leave_frame >= LEAVE_OWN_FRAMES || back_in_world()) && g_ui_before != NULL;
}

static int g_modal_sharp;        /* the last modal's EidosUiView.sharp: it goes as it stood */

int ui_leave_picture(EidosUiView *view)
{
    if (ui_before_due() && g_ui_before_w == ui_canvas_pw(&g_ui_canvas) && g_ui_before_h == ui_canvas_ph(&g_ui_canvas)) {
        if (!g_ui_before_shown) {
            g_ui_before_shown = 1;
            ui_fade_start();
        }
        ui_paint_touch(&g_ui_canvas);
        memcpy(g_ui_canvas.rgba, g_ui_before, (size_t)g_ui_before_w * (size_t)g_ui_before_h * 4);
        view->blur = 0;
        return 1;
    }
    eidos_ui_hold_canvas();
    view->blur = 1;
    view->sharp = g_modal_sharp;
    return 0;
}
static u32 g_dark_prev;
static int g_fade_rising;        /* the game's fader is on its way to black (between two of its levels too) */
static int g_holding;            /* an app's picture held through its fade */
extern int FADE_IsActive(void) __attribute__((weak));

void eidos_ui_crossfade(void)
{
    ui_fade_start();
}

int g_ui_own_reveal;         /* the recipe draws its own reveal */

void eidos_ui_own_reveal(void)
{
    g_ui_own_reveal = 1;
}

int g_ui_no_hold;            /* the recipe draws through the game's fade */

void eidos_ui_no_hold(void)
{
    g_ui_no_hold = 1;
}

int eidos_ui_holding(void)
{
    return g_holding;
}

void eidos_ui_hold_canvas(void)
{
    if (g_ui_prev != NULL && g_ui_prev_w == ui_canvas_pw(&g_ui_canvas) && g_ui_prev_h == ui_canvas_ph(&g_ui_canvas)) {
        ui_paint_touch(&g_ui_canvas);
        memcpy(g_ui_canvas.rgba, g_ui_prev, (size_t)g_ui_prev_w * (size_t)g_ui_prev_h * 4);
    }
}

/* For the log: the top proc's overlay and step, and its child's. */
static void app_state(u32 *ov, u32 *seq, u32 *child_ov, u32 *child_seq)
{
    const void *cur = ui_game_proc(), *child;

    *ov = *seq = *child_ov = *child_seq = 0xFFFFFFFFu;
    if (cur == NULL) {
        return;
    }
    *ov = rd32(cur, PROC_OVERLAY);
    *seq = rd32(cur, PROC_SEQ);
    child = rdp(cur, PROC_CHILD);
    if (child != NULL) {
        *child_ov = rd32(child, PROC_OVERLAY);
        *child_seq = rd32(child, PROC_SEQ);
    }
}

/* A screen with no one-screen version (the window shows the game's two
 * screens): named in the log once a run, by the overlay of the process on
 * top and of its child, so a player's log says which screen it was (#50:
 * the party list in a mode no recipe took, found only by a report). */
#define FALLBACK_NOTE_FRAMES 180    /* three seconds of the two screens: a screen, not a load between two */

u32 g_ui_fallback_run;          /* frames in a row the two screens have shown */

void ui_fallback_note(void)
{
    static u8 seen[2][64];          /* overlays 0..511, the top process's and its child's */
    u32 ov, seq, cov, cseq;

    if (!eidos_ui_enabled() || ++g_ui_fallback_run != FALLBACK_NOTE_FRAMES) {
        return;
    }
    app_state(&ov, &seq, &cov, &cseq);
    if (ov >= 512u || (cov != 0xFFFFFFFFu && cov >= 512u)) {
        return;
    }
    if ((seen[0][ov >> 3] & (1u << (ov & 7u))) != 0
        && (cov == 0xFFFFFFFFu || (seen[1][cov >> 3] & (1u << (cov & 7u))) != 0)) {
        return;
    }
    seen[0][ov >> 3] |= (u8)(1u << (ov & 7u));
    if (cov != 0xFFFFFFFFu) {
        seen[1][cov >> 3] |= (u8)(1u << (cov & 7u));
        fprintf(stderr, "eidos: one screen: no screen for overlay %u (step %u) under overlay %u: the two screens show\n",
                (unsigned)cov, (unsigned)cseq, (unsigned)ov);
    } else {
        fprintf(stderr, "eidos: one screen: no screen for overlay %u (step %u): the two screens show\n",
                (unsigned)ov, (unsigned)seq);
    }
}

/* An app closes with the game's wipe (WIPE_SYS_Start: a fade out of about
 * 18 frames) and its process ends only after it.  B, then a wipe running
 * within a few frames, is the app closing: the interface does not wait for
 * the process's end.  g_leave_guess: the frame that was taken as a close,
 * until the process's end confirms it. */

extern int WIPE_SYS_EndCheck(void) __attribute__((weak));
static u32 g_leave_guess;

void ui_leave_check(EidosUiView *view)
{
    u32 dark;

    g_lower_only = view->lower_only;
    dark = ui_game_darkness();
    if (!g_ui_leaving && view->blur) {
        g_modal_sharp = view->sharp;
    }
    if (!g_ui_leaving && !view->blur && view->mode == EIDOS_VIEW_WORLD && !view->hold_world) {
        /* the world with no app over it: its process is the one to know */
        u32 ov, sq, cov, csq;

        app_state(&ov, &sq, &cov, &csq);
        if (cov == 0xFFFFFFFFu && sq == 2u) {
            g_world_ov = ov;
        }
    }

    {
        /* the world's own screen (the main engine) only: a scene change
         * fades the bottom screen alone */
        u32 mb = bw_io_read16(0x0400006Cu), f = 0;

        if (((mb >> 14) & 3u) == 2u) {
            f = mb & 0x1Fu;
        } else if (((bw_io_read16(0x04000050u) >> 6) & 3u) == 3u) {
            f = bw_io_read16(0x04000054u) & 0x1Fu;
        }
        view->dark = (int)(f > 16u ? 16u : f);
    }
    if (ui_getenv("EIDOS_UI_DARK_LOG") != NULL) {
        u32 ov, sq, cov, csq;

        app_state(&ov, &sq, &cov, &csq);
        fprintf(stderr, "eidos: ui %u %s dark %u blur %d leaving %d proc %d/%d child %d/%d wipe %d\n",
                (unsigned)bw_input_frame_number(), g_ui_scene, (unsigned)dark, view->blur,
                g_ui_leaving, (int)ov, (int)sq, (int)cov, (int)csq,
                WIPE_SYS_EndCheck != NULL ? !WIPE_SYS_EndCheck() : -1);
    }
    {
        /* B, then the game's wipe on a screen that has been up for a while
         * (not its opening wipe): the app is closing.  The scene before
         * comes back at once: B goes back to it. */
        u32 now = bw_input_frame_number();

        if (view->blur && !g_ui_leaving && g_ui_before != NULL && now - g_ui_b_frame < 60u && g_ui_scene_frames > 30
            && WIPE_SYS_EndCheck != NULL && WIPE_SYS_EndCheck() == 0) {
            g_ui_leaving = 1;
            g_ui_leave_frame = now - LEAVE_OWN_FRAMES;
            g_ui_before_shown = 0;
            g_leave_guess = now == 0u ? 1u : now;
        }
        if (g_ui_leaving && g_leave_guess != 0u) {
            if (app_ending() || back_in_world()) {
                g_leave_guess = 0;          /* it did close */
            } else if (now - g_leave_guess > 90u) {
                g_leave_guess = 0;          /* it did not: back to the app */
                g_ui_leaving = 0;
                ui_fade_start();
            }
        } else if (!g_ui_leaving) {
            g_leave_guess = 0;
        }
    }

    /* The game's fader (FADE_Start) can take several frames for one level of darkness (the nickname
     * question's end: a level every third frame).  Between two levels the darkness stands still, yet the
     * fade to black goes on: it counts as going out from its first rise until the fader stops or the
     * darkness falls.  (Read by the rises alone, such a fade held the picture on each rise and let it go
     * the frame after with a crossfade from the held one: a moving Pokemon showed as pale copies of
     * itself for the length of the fade.) */
    {
        /* (the game's two faders: FADE_Start's, and the wipe system's, WIPE_SYS_Start: the Pokedex's pages) */
        const int fading = (FADE_IsActive != NULL && FADE_IsActive()) || (WIPE_SYS_EndCheck != NULL && !WIPE_SYS_EndCheck());

        if (dark > g_dark_prev) {
            g_fade_rising = 1;
        } else if (dark < g_dark_prev || !fading) {
            g_fade_rising = 0;
        }
    }
    int fading_out = dark > g_dark_prev || dark >= 16u || g_fade_rising;

    if (ui_getenv("EIDOS_UI_FADE_LOG") != NULL && (dark != 0u || g_dark_prev != 0u || g_holding || g_ui_leaving || g_ui_fade_left > 0)) {
        fprintf(stderr, "eidos: ui fade: frame %u scene %s dark %u (before %u) holding %d leaving %d ending %d fade left %d"
                " canvas %dx%d k %d, last %dx%d k %d, before %dx%d k %d\n",
                (unsigned)bw_input_frame_number(), g_ui_scene != NULL ? g_ui_scene : "-", (unsigned)dark, (unsigned)g_dark_prev, g_holding,
                g_ui_leaving, app_ending(), g_ui_fade_left, g_ui_canvas.w, g_ui_canvas.h, g_ui_k, g_ui_prev_w, g_ui_prev_h, g_prev_k,
                g_ui_before_w, g_ui_before_h, g_ui_before_k);
    }
    if (view->blur && !g_ui_leaving && app_ending()) {
        g_ui_leaving = 1;
        g_ui_leave_frame = bw_input_frame_number();
        g_ui_before_shown = 0;
    } else if (g_ui_leaving && dark < g_dark_prev && !app_ending()) {
        g_ui_leaving = 0;                  /* it fades back in: the same app */
        ui_fade_start();
    }
    g_dark_prev = dark;
    /* (A still picture is held while the game fades or loads; the game keeps
     * its own speed through that wait: run faster, its music ran faster too.) */
    if (g_ui_leaving) {
        /* the modal's last picture stays, over the blurred world, until the
         * next scene is up and crossfades from it: no empty frames while
         * the game fades and loads */
        /* the scene the app goes back to (the menu), over the world as it
         * was, once no next app has opened (ui_leave_picture) */
        (void)ui_leave_picture(view);
        g_ui_take = 0;
        view->hide_2d = 1;
        view->no_fade = 1;
        view->hold_world = 1;
    } else if (view->blur) {
        /* an app between two of its own screens: the game fades to black
         * and back; its last picture stays instead, and the next screen
         * crossfades from it, so the window never goes dark */
        if (fading_out && g_ui_scene_frames > 0 && !g_ui_no_hold) {
            eidos_ui_hold_canvas();
            g_holding = 1;
        } else if (g_holding) {
            g_holding = 0;
            if (!g_ui_own_reveal) {
                ui_fade_start();
            }
        }
    } else if (!view->no_fade && !view->own_fade) {
        /* The interface fades with the game: a screen that leaves with a
         * fade to black (the title, a menu, a battle) takes the interface
         * down with it instead of dropping it at the end.  Over the world
         * the world's own screen counts. */
        u32 d = view->mode == EIDOS_VIEW_WORLD ? (u32)view->dark : (dark > 16u ? 16u : dark);

        if (d > 0u) {
            u8 *p = g_ui_canvas.rgba, *end = p + (size_t)ui_canvas_pw(&g_ui_canvas) * (size_t)ui_canvas_ph(&g_ui_canvas) * 4;
            u32 k = 16u - d;

            ui_paint_touch(&g_ui_canvas);
            for (; p < end; p += 4) {
                u32 v;

                /* (most of the canvas is empty, 0 in all four bytes, and
                 * stays 0: those pixels are passed over) */
                memcpy(&v, p, 4);
                if (v == 0u) {
                    continue;
                }
                p[0] = (u8)(p[0] * k / 16u);
                p[1] = (u8)(p[1] * k / 16u);
                p[2] = (u8)(p[2] * k / 16u);
            }
        }
    }
}

/* The scene on show changes from g_ui_shown to r: back to a scene under it (the
 * ones above it are closed), or a new one over it (g_ui_shown's last picture,
 * g_ui_prev, kept as it was drawn).  Called before g_ui_prev is fitted to r's
 * canvas. */
void ui_history_step(const void *r)
{
    int i;

    for (i = 0; i < g_nhist && g_hist[i].scene != r; i++) {
    }
    if (i < g_nhist) {
        while (g_nhist > i) {
            free(g_hist[--g_nhist].px);
        }
    } else if (g_ui_shown != NULL && g_ui_prev != NULL && g_ui_prev_w > 0 && g_ui_prev_h > 0) {
        size_t n = (size_t)g_ui_prev_w * (size_t)g_ui_prev_h * 4;
        u8 *px = (u8 *)malloc(n);

        if (px != NULL) {
            if (g_nhist == HIST_MAX) {
                free(g_hist[0].px);
                memmove(&g_hist[0], &g_hist[1], sizeof g_hist[0] * (HIST_MAX - 1));
                g_nhist--;
            }
            memcpy(px, g_ui_prev, n);
            g_hist[g_nhist].scene = g_ui_shown;
            g_hist[g_nhist].px = px;
            g_hist[g_nhist].w = g_ui_prev_w;
            g_hist[g_nhist].h = g_ui_prev_h;
            g_hist[g_nhist].k = g_prev_k;
            g_nhist++;
        }
    }
    g_ui_before = g_nhist > 0 ? g_hist[g_nhist - 1].px : NULL;
    g_ui_before_w = g_nhist > 0 ? g_hist[g_nhist - 1].w : 0;
    g_ui_before_h = g_nhist > 0 ? g_hist[g_nhist - 1].h : 0;
    g_ui_before_k = g_nhist > 0 ? g_hist[g_nhist - 1].k : 0;
}

void ui_fade_start(void)
{
    size_t n;

    if (g_ui_prev == NULL || g_ui_prev_w <= 0) {
        return;
    }
    n = (size_t)g_ui_prev_w * (size_t)g_ui_prev_h * 4;
    if (g_ui_fade_from == NULL || g_ui_fade_w * g_ui_fade_h != g_ui_prev_w * g_ui_prev_h) {
        free(g_ui_fade_from);
        g_ui_fade_from = (u8 *)malloc(n);
        if (g_ui_fade_from == NULL) {
            return;
        }
    }
    memcpy(g_ui_fade_from, g_ui_prev, n);
    g_ui_fade_w = g_ui_prev_w;
    g_ui_fade_h = g_ui_prev_h;
    g_ui_fade_left = FADE_FRAMES;
}

/* t in 0..256: the share of the new picture, eased out. */
static int ease(int left, int total)
{
    int t = (total - left) * 256 / total;

    return 256 - (256 - t) * (256 - t) / 256;
}

/* The canvas laid on black (EidosUiView.black_world): what is see-through while it fades in shows no game. */
void ui_black_under(EidosUiCanvas *cv)
{
    u8 *p = cv->rgba, *end = p + (size_t)ui_canvas_pw(cv) * (size_t)ui_canvas_ph(cv) * 4u;
    int changed = 0;

    ui_paint_touch(cv);
    for (; p < end; p += 4) {
        while (end - p >= 256 && ui_all_opaque(p, 64)) {
            p += 256;                   /* (most of a page) */
        }
        if (p >= end) {
            break;
        }
        if (p[3] != 255u) {
            p[0] = (u8)(p[0] * p[3] / 255u);
            p[1] = (u8)(p[1] * p[3] / 255u);
            p[2] = (u8)(p[2] * p[3] / 255u);
            p[3] = 255u;
            changed = 1;
        }
    }
    cv->generation += (u32)changed;
}

void ui_fade_apply(EidosUiCanvas *cv)
{
    const int pw = ui_canvas_pw(cv), ph = ui_canvas_ph(cv);
    int t, slide, x, y;
    u8 *d = cv->rgba;

    if (g_ui_fade_left <= 0) {
        return;
    }
    ui_paint_touch(cv);
    t = ease(g_ui_fade_left, FADE_FRAMES);
    slide = SLIDE_PIXELS * ui_canvas_sub(cv) * (256 - t) / 256;
    if (slide > 0) {
        /* the new picture settles from below: move it down slide rows */
        memmove(d + (size_t)slide * pw * 4, d, (size_t)(ph - slide) * pw * 4);
        memset(d, 0, (size_t)slide * pw * 4);
    }
    for (y = 0; y < ph; y++) {
        for (x = 0; x < pw; x++) {
            u8 *n = d + ((size_t)y * pw + x) * 4;
            int na = n[3] * t / 256, oa = 0, a, k;
            const u8 *o = NULL;

            if (g_ui_fade_from != NULL && x < g_ui_fade_w && y < g_ui_fade_h) {
                o = g_ui_fade_from + ((size_t)y * g_ui_fade_w + x) * 4;
                oa = o[3] * (256 - t) / 256;
            }
            /* One side alone (most pixels): the weighted mean below is
             * that side's own colour exactly, with its weight as alpha,
             * so the three divisions are left out. */
            if (oa == 0) {
                n[3] = (u8)na;
                continue;
            }
            if (na == 0) {
                n[0] = o[0];
                n[1] = o[1];
                n[2] = o[2];
                n[3] = (u8)oa;
                continue;
            }
            a = na + oa;
            if (a <= 0) {
                n[3] = 0;
                continue;
            }
            for (k = 0; k < 3; k++) {
                n[k] = (u8)((n[k] * na + (o != NULL ? o[k] * oa : 0)) / a);
            }
            n[3] = (u8)(a > 255 ? 255 : a);
        }
    }
    g_ui_fade_left--;
    cv->generation++;
}

void ui_ring_apply(EidosUiCtx *c)
{
    int r, a;

    if (g_ui_pressed && g_ui_mx >= 0) {
        g_ring_x = g_ui_mx;
        g_ring_y = g_ui_my;
        g_ring_age = 0;
    }
    if (g_ring_x < 0 || g_ring_age >= RING_FRAMES) {
        return;
    }
    r = 2 + g_ring_age;
    a = 200 * (RING_FRAMES - g_ring_age) / RING_FRAMES;
    {
        int ox = c->ox, oy = c->oy;

        c->ox = c->oy = 0;
        ui_ellipse(c, g_ring_x - r, g_ring_y - r, 2 * r + 1, 2 * r + 1, UI_NONE, UI_WHITE, a);
        c->ox = ox;
        c->oy = oy;
    }
    g_ring_age++;
}

/* Whether a row of n bytes (a multiple of 4) is the same in both. */
static int same_row(const u8 *a, const u8 *b, size_t n)
{
#if defined(__wasm__)
    /* (this build's memcmp goes byte by byte) */
    for (; n >= 32u; n -= 32u, a += 32, b += 32) {
        unsigned long long x[4], y[4];

        memcpy(x, a, sizeof x);
        memcpy(y, b, sizeof y);
        if (((x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3])) != 0u) {
            return 0;
        }
    }
#endif
    return memcmp(a, b, n) == 0;
}

/* The frame's picture is kept for the next frame (the held pictures, the
 * crossfades).  A frame that drew the same picture as the one before (a
 * menu at rest) keeps the last frame's generation, so the platform does not
 * send it to the GPU again (engine/platform's set_ui_canvas), and the copy
 * is left out. */
void ui_keep_prev(EidosUiCanvas *cv)
{
    static u32 shown_gen;
    static int shown_ok;
    const int pw = ui_canvas_pw(cv), ph = ui_canvas_ph(cv);
    size_t n = (size_t)pw * (size_t)ph * 4;
    int y0, y1;
    const int part = ui_paint(&y0, &y1);        /* only the rows y0 up to y1 can differ */

    if (g_ui_prev == NULL || g_ui_prev_w != pw || g_ui_prev_h != ph) {
        free(g_ui_prev);
        g_ui_prev = (u8 *)malloc(n);
        g_ui_prev_w = g_ui_prev != NULL ? pw : 0;
        g_ui_prev_h = g_ui_prev != NULL ? ph : 0;
        shown_ok = 0;
    }
    g_prev_k = g_ui_k;
    if (g_ui_prev == NULL) {
        return;
    }
    if (shown_ok) {
        /* The first and the last rows that differ: the rows around them
         * are the same in both, so only the band between is copied (most
         * frames change a small part of the interface). */
        /* (ui_paint: the rows outside y0 to y1 are the same) */
        size_t row = (size_t)pw * 4, first, last, h = part ? (size_t)y1 : (size_t)ph;

        for (first = part ? (size_t)y0 : 0; first < h && same_row(g_ui_prev + first * row, cv->rgba + first * row, row); first++) {
        }
        if (first >= h) {
            cv->generation = shown_gen;
            return;
        }
        for (last = h; last > first + 1 && same_row(g_ui_prev + (last - 1) * row, cv->rgba + (last - 1) * row, row);
             last--) {
        }
        memcpy(g_ui_prev + first * row, cv->rgba + first * row, (last - first) * row);
        cv->from = shown_gen;
        cv->y0 = (int)first;
        cv->y1 = (int)last;
    } else {
        memcpy(g_ui_prev, cv->rgba, n);
        cv->from = cv->generation;      /* (from none) */
    }
    shown_gen = cv->generation;
    shown_ok = 1;
}
