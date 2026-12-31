/*
 * engine/ui/menus/catch.c -- after a catch: the Pokedex registration and the nickname
 * question.
 */

#include "menus.h"
#include "dex_data.h"
#include "theme_pages.h"

extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) MN_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */
/* (a party Pokemon starts with its box record: the box's test reads both) */
extern u32 POKE_TOOL_IsBoxShiny(void *boxMon) MN_WEAK;
/* sdk/ui_catch.c: the card draws, so the registration does not fade between its two DS screens
 * (stubs/ov/patch_ov207_zukan_toroku_graphic.c) */
extern void bw_ui_catch_mark(void) MN_WEAK;

static const u8 *catch_work(const u8 **ret)
{
    void *gs = ui_game_system(), *cur, *inner;
    const u8 *rw;

    *ret = NULL;
    if (gs == NULL || (cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS))) == NULL || rd32(cur, 0x04) != 92 || (rw = rdp(cur, 0x14)) == NULL) {
        return NULL;
    }
    inner = rdp(rw, 0x40) != NULL ? rdp(rdp(rw, 0x40), 0x08) : NULL;
    if (inner == NULL || rd32(inner, 0x04) != 207 || rd32(inner, 0x08) < 2u) {
        return NULL;
    }
    *ret = rw;
    return (const u8 *)rdp(inner, 0x14);
}

static int catch_match(void)
{
    const u8 *rw, *tw = catch_work(&rw);

    return tw != NULL && rdp(tw, 0x24) != NULL;
}

/* Whether the game is asking: ZukanNicknameWork.pauseFlag (+0x4C, ZUKAN_NICKNAME_UpdateInfoWindow) is 2
 * from the frame it shows its YES / NO to the frame it takes an answer, and 3 after (it then puts the
 * buttons away, BTLV_INPUT_ChangeScreen 0).  #50: the answers were drawn for as long as the input
 * existed, so once NO was taken they stayed over the next message with YES lit, because the game's
 * cursor goes back to the first entry when a choice is taken. */
static int catch_asking(const u8 *nk)
{
    return rd32(nk, 0x4C) == 2u && rdp(nk, 0x54) != NULL;
}

/* The question's cursor, the battle input's (BtlvInput +0x68, bits 5..8: 0 YES, 1 NO), or -1 while the game
 * hides it (BtlvInput.cursorVisible, +0x274, ZukanNicknameWork's soundEnabled: after a touch).  #45: the
 * answers showed no cursor at all. */
static int catch_cursor(const u8 *nk)
{
    const u8 *bi = rdp(nk, 0x54), *vis;

    if (bi == NULL) {
        return -1;
    }
    vis = (const u8 *)rdp(bi, 0x274);
    if (vis != NULL && *vis == 0) {
        return -1;
    }
    return ((rd32(bi, 0x68) >> 5) & 15u) == 1u ? 1 : 0;
}

/* The answer to show lit.  The game takes A (the entry under its cursor), B (NO) or a touch, then puts
 * its cursor back on the first entry and runs the button's own animation for about ten frames before it
 * says it has the answer (BTLV_INPUT_ProcessTouchInput): through those frames the answer taken stays
 * lit, not the cursor (#50: NO, taken, showed YES lit).  -1: no cursor to show. */
static int g_catch_taken = -1;
/* The frame the answer was taken on.  An answer the game has not acted on CATCH_TAKEN_FRAMES later was never its
 * own (a B or A pressed before the game reads the answers, a click its touch missed): the game's cursor is lit
 * again.  Kept, it stayed lit for the rest of the question while the keys moved the game's cursor (#74: NO lit, YES
 * taken). */
static u32 g_catch_taken_at;
#define CATCH_TAKEN_FRAMES 24u

static void catch_take(int answer)
{
    g_catch_taken = answer;
    g_catch_taken_at = bw_input_frame_number();
}

/* Whether a press does something now: the registration reads the keys in its step 1 (state 0), and under this
 * card a press in its step 0 (the fade in) is kept for that step (stubs/ov/patch_ov207_zukan_toroku_graphic.c);
 * the question's side (state 1) takes them as the game's message and its answers do.  In the registration's
 * later steps (the Pokedex page that opens and goes) the game reads no key: the hint bar names none there (it
 * said "Next" all through, and each press looked lost). */
static int catch_takes_key(const u8 *tw)
{
    return rd32(tw, 0x10) != 0u || rd32(tw, 0x14) <= 1u;
}

/* A tap on the picture goes on, as the A of the bar does. */
static void catch_tap_on(const u8 *tw, int w, int h)
{
    if (catch_takes_key(tw) && (eidos_ui_hit(ui_rect(0, 0, w, h)) & EIDOS_UI_CLICK)) {
        eidos_ui_press(BW_KEY_A, 4);
    }
}

/* The question's side (ZukanTorokuWork.state 1) shows one message after another in the game's window: the
 * question, then, after NO, "... was transferred to BOX 1".  Between two of them the game has no window for a
 * frame.  The box stays through that frame, empty, at its last height: it went for the frame, and the ground
 * under it showed down to the hint bar (a blink of the whole lower part).  Returns 1 when *bh is such a kept
 * height. */
static int g_catch_box_h;

static int catch_box_gap(const u8 *tw, int *bh)
{
    if (rd32(tw, 0x10) == 0u) {
        g_catch_box_h = 0;
        return 0;
    }
    if (*bh > 0) {
        g_catch_box_h = *bh;
        return 0;
    }
    if (g_catch_box_h > 0) {
        *bh = g_catch_box_h;
        return 1;
    }
    return 0;
}

static int catch_lit(const u8 *nk)
{
    static u32 last;
    int cur = catch_cursor(nk);
    u32 k;

    if (!catch_asking(nk)) {
        g_catch_taken = -1;
        return -1;
    }
    if (g_catch_taken >= 0 && bw_input_frame_number() - g_catch_taken_at > CATCH_TAKEN_FRAMES) {
        g_catch_taken = -1;             /* (the game did not take it: its cursor again) */
    }
    k = eidos_ui_keys_seen(&last);
    if (g_catch_taken < 0) {
        if (k & BW_KEY_B) {
            catch_take(1);
        } else if ((k & BW_KEY_A) && cur >= 0) {
            catch_take(cur);
        }
    }
    return g_catch_taken >= 0 ? g_catch_taken : cur;
}

/* For the speech (engine/access/battle_catch.c): 0 the screen is not up; 1 the
 * Pokedex registration, 2 the question's side.  `mon`: the caught Pokemon;
 * `answer`: 0 YES, 1 NO, -1 while the game does not ask. */
int eidos_ui_catch_now(const void **mon, int *answer)
{
    const u8 *rw, *tw = catch_work(&rw), *nk = tw != NULL ? rdp(tw, 0x24) : NULL;

    *mon = NULL;
    *answer = -1;
    if (nk == NULL) {
        return 0;
    }
    *mon = rdp(rw, 0x08);
    if (rd32(tw, 0x10) == 0u) {
        return 1;
    }
    *answer = catch_lit(nk);
    return 2;
}

/*
 * The registration (ZukanTorokuWork.state 0): the style's own Pokedex screen (recipe_dex.c, ui_dex_registration).
 * On the DS it is the Pokedex page of the caught Pokemon (ov206 zukan_info.c, the widget at ZukanTorokuWork +0x20);
 * here the Pokedex opens as it opens from the menu, on the caught species with its facts still unknown (the
 * screen's "seen" look), and the facts become known one after the other.  It follows the game's own steps:
 *   - the Pokedex opens while the game fades its screen in and starts its page (ZukanTorokuWork.step 0, 23
 *     frames, then ZukanInfo.animState 1, 15 frames): 26 frames to slide open, 10 for its screens to come on,
 *     the Pokedex's own opening times;
 *   - the facts appear with the game's page window (ZukanInfo.animState 2: windowBottom, +0x68, from 0x88 to 16,
 *     120 frames): category, type, height, weight, entry, and a moment before its end the species counts as
 *     owned on the Pokedex's counter (before the end, so a player who pressed early still sees it count);
 *   - the Pokedex closes when the game moves the Pokemon to the question's ground (animState 4, 77 frames): its
 *     screens go off (10 frames), it slides shut (26), and the question's ground stands for the rest.
 * The game runs this state only for a species caught for the first time; a second one of a species goes straight
 * to the question (state 1), so the Pokedex shows once a species.
 */
static u32 g_reg_from;          /* the frame the registration began (0: not begun) */
static u32 g_reg_close;         /* the frame the Pokedex began to close (0: it has not) */
static int g_reg_gone;          /* it has closed: the question's ground shows */

/* The facts that are known by now (kit.h's bits), and whether the species counts as owned. */
static int catch_facts(const u8 *zi, int *owned)
{
    const u32 as = rd32(zi, 0x54);
    const int reveal = as <= 1u ? 0 : as == 2u ? (0x88 - (int)rd32(zi, 0x68)) * 256 / (0x88 - 16) : 256;
    int facts = 0;

    facts |= reveal >= 96 ? 1 : 0;      /* the category */
    facts |= reveal >= 128 ? 2 : 0;     /* the type */
    facts |= reveal >= 160 ? 4 : 0;     /* the height */
    facts |= reveal >= 192 ? 8 : 0;     /* the weight */
    facts |= reveal >= 224 ? 16 : 0;    /* the entry */
    *owned = reveal >= 240;
    return facts;
}

/* 1 when the Pokedex drew this frame (the registration's own screen); 0: the question's ground is to be drawn. */
static int catch_registration(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const u8 *tw, int species,
                              int form, int gender, int shiny)
{
    const u8 *zi = (const u8 *)rdp(tw, 0x20);
    u32 as, e;
    int open, facts, owned;

    if (rd32(tw, 0x10) != 0u || zi == NULL || species <= 0) {
        return 0;
    }
    as = rd32(zi, 0x54);
    if (g_reg_from == 0u) {
        g_reg_from = in->frame != 0u ? in->frame : 1u;
    }
    e = in->frame - g_reg_from;
    open = e < 26u ? (int)e * 200 / 26 : e < 36u ? 200 + (int)(e - 26u) * 56 / 10 : 256;
    facts = catch_facts(zi, &owned);
    if (as >= 4u) {
        u32 d;

        if (g_reg_close == 0u) {
            g_reg_close = in->frame != 0u ? in->frame : 1u;
        }
        d = in->frame - g_reg_close;
        if (d >= 36u || as != 4u) {
            if (!g_reg_gone) {
                g_reg_gone = 1;
                eidos_ui_crossfade();
            }
            return 0;
        }
        open = d < 10u ? 256 - (int)d * 56 / 10 : 200 - (int)(d - 10u) * 200 / 26;
    }
    ui_dex_registration(c, view, in, species, form, gender, shiny, open, facts, owned, catch_takes_key(tw));
    return 1;
}

/* The registration and the question on the theme's own Pokedex page: it stands from the one to the other. */
static void catch_page(EidosUiCtx *c, const EidosUiFrame *in, const u8 *rw, const u8 *tw, const u8 *nk, int species, int form,
                       int gender, int shiny)
{
    static const int tap_y[2] = { 56, 104 };
    const u8 *zi = (const u8 *)rdp(tw, 0x20);
    UiDexCatch k;
    int taken;

    memset(&k, 0, sizeof k);
    k.species = species;
    k.form = form;
    k.gender = gender;
    k.shiny = shiny;
    k.fresh = rd32(rw, 0x0C) == 0u;
    k.question = rd32(tw, 0x10) != 0u;
    k.answer = -2;
    k.facts = 31;
    k.owned = 1;
    k.takes_key = catch_takes_key(tw);
    if (!k.question && zi != NULL) {
        k.facts = catch_facts(zi, &k.owned);
    } else if (k.question) {
        const void *win = rdp(nk, 0x24);

        k.asks = win != NULL && ui_textbox_h(win) > 0 ? ui_bmpwin_bmp(win) : NULL;
        if (k.asks != NULL && catch_asking(nk)) {
            k.answer = catch_lit(nk);
        }
    }
    taken = ui_dex_new(c, in, &k);
    if (taken >= 0) {
        catch_take(taken);
        eidos_ui_tap(127, tap_y[taken], 3);
    }
}

static void catch_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "No" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const char *const hints_next[] = { "A", "Next" };
    static const u32 keys_next[] = { BW_KEY_A };
    const u8 *rw, *tw = catch_work(&rw), *nk;
    int cw = c->canvas->w, ch = c->canvas->h, species = 0, form = 0, gender = 0, shiny = 0, t1 = -1, t2 = -1;
    int px, py, pw = 280, ph = 136, bx, by, bw, bh, i, gap;
    char name[32] = "", num[16];
    void *mon;

    (void)in;
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    if (tw == NULL || (nk = (const u8 *)rdp(tw, 0x24)) == NULL) {
        return;
    }
    /* The registration (ZukanTorokuWork.state 0, +0x10) is two screens on the DS, the Pokedex page and the
     * question's ground, and the game goes from one to the other in the dark (ZUKAN_TOROKU_GRAPHIC_Main,
     * steps 3 and 4; under this scene they take a frame each, stubs/ov/patch_ov207_zukan_toroku_graphic.c).
     * The interface draws through all of the state's fades: it is not held.  Held, the picture stood still
     * while the game waited, and during a stepped fade it was held on each step and let go the frame after,
     * each time with a crossfade from its own held picture: the Pokemon showed as pale copies of itself.
     * The question's own end (state 1: a fade to black, then the name screen or the field) is held as
     * every app's is. */
    if (rd32(tw, 0x10) == 0u) {
        eidos_ui_no_hold();
    }
    if (bw_ui_catch_mark != NULL) {
        bw_ui_catch_mark();
    }
    if (getenv("EIDOS_CATCH_LOG") != NULL) {
        /* (research: the registration's state, step and fade level as they change, and each A or B pressed) */
        static u32 last = 0xFFFFFFFFu, seen;
        const u32 now = (rd32(tw, 0x10) << 16) | (rd32(tw, 0x14) << 8) | (rd32(tw, 0x18) & 0xFFu), k = eidos_ui_keys_seen(&seen);

        if (now != last || (k & (BW_KEY_A | BW_KEY_B)) != 0u) {
            fprintf(stderr, "eidos: catch: frame %u state %u step %u fade %u asking %d%s\n", (unsigned)in->frame, (unsigned)rd32(tw, 0x10),
                    (unsigned)rd32(tw, 0x14), (unsigned)rd32(tw, 0x18), catch_asking(nk), (k & BW_KEY_A) ? " A" : (k & BW_KEY_B) ? " B" : "");
            last = now;
        }
    }
    mon = rdp(rw, 0x08);
    if (mon != NULL && POKE_TOOL_GetPartyValue != NULL) {
        species = (int)POKE_TOOL_GetPartyValue(mon, 5, 0);
        form = (int)POKE_TOOL_GetPartyValue(mon, 0x6F, 0);      /* (arm9 poke_tool_param.h POKE_TOOL_PARAM_FORM) */
        gender = (int)POKE_TOOL_GetPartyValue(mon, PARAM_GENDER, 0);
        shiny = POKE_TOOL_IsBoxShiny != NULL && POKE_TOOL_IsBoxShiny(mon) != 0;
    }
    if (species > 0 && UI_THEME_PAGE(dex)) {
        catch_page(c, in, rw, tw, nk, species, form, gender, shiny);
        return;
    }
    if (catch_registration(c, view, in, tw, species, form, gender, shiny)) {
        return;
    }
    {
        /* a theme's own screen (the DS's: the Pokemon in a light on the
         * screen's ground, its name under it, the question in the theme's
         * message box, the answers in its choice box) */
        int sz = ch - ui_bar_h(c) - 150 > 128 ? 128 : 96, sx = (cw - sz) / 2, sy = 14;

        if (ui_part_at(c, "catch-ground", sx, sy, sz, sz)) {
            int ny = sy + sz + 6, tw2;

            if (bw_dex_species_exists((u32)species)) {
                ui_mon_front_form_draw(c, (u16)species, (u8)form, gender, shiny, in->frame, sx, sy, sz, sz);
                ui_species_name(species, name, (int)sizeof name);
                ui_species_form_types(species, form, &t1, &t2);
                snprintf(num, sizeof num, ui_trf("No. %03d"), species);
                tw2 = ui_text_w(name, UI_FONT_LARGE) * 2;
                ui_text(c, (cw - tw2) / 2, ny, name, UI_RAW(0xFFFFFFu), (s32)UI_RAW(0x101820u), UI_FONT_LARGE, 2);
                ui_text(c, (cw - tw2) / 2 - 8 - ui_text_w(num, UI_FONT_SMALL), ny + 10, num, UI_RAW(0xD0E8E8u),
                        (s32)UI_RAW(0x101820u), UI_FONT_SMALL, 1);
                if (t1 >= 0) {
                    ui_type_tag(c, (cw + tw2) / 2 + 8, ny + 8, 52, t1);
                }
                if (t2 >= 0 && t2 != t1) {
                    ui_type_tag(c, (cw + tw2) / 2 + 64, ny + 8, 52, t2);
                }
            }
            bw = cw - 40 < 420 ? cw - 40 : 420;
            bh = ui_textbox_h(rdp(nk, 0x24));
            gap = catch_box_gap(tw, &bh);
            bx = (cw - bw) / 2;
            by = ch - ui_bar_h(c) - 8 - (bh > 0 ? bh : 42);
            if (bh > 0) {
                u32 fill = 0, edge = 0, ink = UI_RAW(0x202020u), shd = UI_RAW(0xC4C4C4u);

                ui_theme_active()->textbox(c, UI_TEXTBOX_NARRATION | 16, bx, by, bw, bh, &fill, &edge, &ink, &shd);
                if (!gap) {
                    ui_letters(c, ui_bmpwin_bmp(rdp(nk, 0x24)), bx + 12, by + 7, ink, shd, NULL, NULL);
                }
            }
            /* the answers come with the question, not before it (the game makes its yes/no
             * input when the screen starts) */
            if (bh > 0 && catch_asking(nk) && ui_theme_active()->choice_row != NULL) {
                static const char *const yn2[2] = { "YES", "NO" };
                static const int tap_y2[2] = { 56, 104 };
                int lw = 84, lx = bx + bw - lw, ly = by - 6 - (2 * 18 + 8), hov = -1, lit = catch_lit(nk);

                ui_textbox_frame(c, UI_TEXTBOX_NARRATION, lx, ly, lw, 2 * 18 + 8);
                for (i = 0; i < 2; i++) {
                    EidosUiRect r = { lx + 3, ly + 4 + i * 18, lw - 6, 18 };

                    if (eidos_ui_hit(r) & EIDOS_UI_HOVER) {
                        hov = i;
                    }
                }
                for (i = 0; i < 2; i++) {
                    EidosUiRect r = { lx + 3, ly + 4 + i * 18, lw - 6, 18 };

                    /* lit: the answer taken, else the pointer's, else the game's cursor */
                    ui_theme_active()->choice_row(c, UI_CHOICE_WHITE, r.x, r.y, r.w, r.h, ui_tr(yn2[i]),
                                                  g_catch_taken >= 0 ? g_catch_taken == i : hov >= 0 ? hov == i : lit == i);
                    if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
                        catch_take(i);
                        eidos_ui_tap(127, tap_y2[i], 3);
                    }
                }
            }
            if (bh > 0 && catch_asking(nk)) {
                ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
            } else {
                catch_tap_on(tw, cw, ch - ui_bar_h(c));
                ui_hints(c, ch - ui_bar_h(c), cw, hints_next, catch_takes_key(tw) ? 1 : 0, keys_next);
            }
            return;
        }
    }
    /* the card */
    px = (cw - pw) / 2;
    py = (ch - ui_bar_h(c) - 70 - ph) / 2;
    if (py < 4) py = 4;
    (void)ui_window(c, "catch", &px, &py, &pw, &ph, &ui_look_catch);
    if (rd32(rw, 0x0C) == 0) {
        ui_text(c, px + 10, py + 4, ui_tr("REGISTERED"), IN_TITLE, IN_SHADOW, UI_FONT_SMALL, 1);
    }
    ui_fill(c, px + 8, py + 17, pw - 16, 1, IN_MEDGE, 255);
    if (bw_dex_species_exists((u32)species)) {
        ui_mon_front_form_draw(c, (u16)species, (u8)form, gender, shiny, in->frame, px + 8, py + 20, 110, 110);
        ui_species_name(species, name, (int)sizeof name);
        ui_species_form_types(species, form, &t1, &t2);
        snprintf(num, sizeof num, ui_trf("No. %03d"), species);
        ui_text(c, px + 128, py + 36, num, UI_GREY, IN_SHADOW, UI_FONT_SMALL, 1);
        ui_text(c, px + 128, py + 50, name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 2);
        if (t1 >= 0) ui_type_tag(c, px + 128, py + 90, 56, t1);
        if (t2 >= 0 && t2 != t1) ui_type_tag(c, px + 190, py + 90, 56, t2);
    }
    /* the question in the battle's box, YES and NO */
    bw = cw - 16 < 300 ? cw - 16 : 300;
    bh = ui_textbox_h(rdp(nk, 0x24));
    gap = catch_box_gap(tw, &bh);
    bx = (cw - bw) / 2;
    by = ch - ui_bar_h(c) - 6 - (bh > 0 ? bh : 42);
    if (bh > 0) {
        ui_panel(c, bx, by, bw, bh, UI_CUT_TL | UI_CUT_BR, 7, UI_BODY, UI_EDGE, 235);
        if (!gap) {
            ui_letters(c, ui_bmpwin_bmp(rdp(nk, 0x24)), bx + 12, by + 7, UI_WHITE, UI_EDGE, NULL, NULL);
        }
    }
    if (bh > 0 && catch_asking(nk)) {
        static const char *const yn[2] = { "YES", "NO" };
        static const int tap_y[2] = { 56, 104 };

        int lit = catch_lit(nk), hov = -1;

        /* one answer lit at a time: the one taken, else the pointer's, else
         * the game's cursor (the pointer on one and the cursor on the other
         * lit both) */
        for (i = 0; i < 2; i++) {
            EidosUiRect r = { bx + bw - 90, by - 4 - 2 * 26 + i * 26, 90, 23 };

            if (eidos_ui_hit(r) & EIDOS_UI_HOVER) {
                hov = i;
            }
        }
        if (g_catch_taken < 0 && hov >= 0) {
            lit = -1;                   /* the tile lights itself under the pointer */
        }
        for (i = 0; i < 2; i++) {
            if (menu_sheet_tile_hit(c, bx + bw - 90, by - 4 - 2 * 26 + i * 26, 90, 23, ui_tr(yn[i]), lit == i)
                & EIDOS_UI_CLICK) {
                catch_take(i);
                eidos_ui_tap(127, tap_y[i], 3);
            }
        }
    }
    if (bh > 0 && catch_asking(nk)) {
        ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    } else {
        catch_tap_on(tw, cw, ch - ui_bar_h(c));
        ui_hints(c, ch - ui_bar_h(c), cw, hints_next, catch_takes_key(tw) ? 1 : 0, keys_next);
    }
}

static void catch_reset(void)
{
    g_catch_taken = -1;
    g_reg_from = 0;
    g_reg_close = 0;
    g_reg_gone = 0;
    g_catch_box_h = 0;
}

const EidosUiRecipe menu_recipe_catch = {
    "catch", catch_match, catch_run, catch_reset, 0
};
