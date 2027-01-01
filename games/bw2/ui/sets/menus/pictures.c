/*
 * games/bw2/ui/sets/menus/pictures.c -- the pages that are one picture of the
 * game's upper screen and leave with any button: the map of the Battle Subway
 * (overlay 317, subway_map_graphic.c), the two boards of the Marine Tube (318,
 * marine_tube_board.c) and the certificate of the Trial House (313,
 * th_award.c).
 *
 * The picture is the one the game draws, with its words. The lower screen has
 * a pattern, and the boards print a text over it in pages of three lines: here
 * all of it stands beside the board, so one press leaves.
 */
#include <stdlib.h>
#include <string.h>

#include "story_page.h"
#include "ui_lang.h"

#define OWN(bank) (0x4000 | (bank))     /* a text bank by this game's own number */

#define OV_CERTIFICATE 313
#define OV_SUBWAY      317
#define OV_BOARD       318

#define BANK_BOARDS 0x4B
#define BANK_PLACES 0x6D
#define PLACE_SUBWAY 48u
#define PLACE_TUBE   144u
#define BANK_TRIAL  0x295               /* of a/0/0/3 */
#define TRIAL_RESULT 0x28u

/* MarineTubeBoardParam, and the steps of MARINE_TUBE_BOARD_Main */
#define PB_BOARD    0x04
#define STEP_PRINT  2u
#define STEP_INPUT  3u
#define PROC_STEP   0x0C                /* Proc.subSeq, Proc.procWork */
#define PROC_PARAM  0x10

static u8 *picture_work(int *which)
{
    static const u16 k_overlay[] = { OV_SUBWAY, OV_BOARD, OV_CERTIFICATE };
    int i;

    for (i = 0; i < 3; i++) {
        u8 *w = (u8 *)app_work(k_overlay[i]);

        if (w != NULL) {
            *which = k_overlay[i];
            return w;
        }
    }
    return NULL;
}

/* The breaks of the DS's narrow window taken out: a word that was cut at one is whole again. */
static void joined(const char *s, char *out, size_t cap)
{
    size_t n = 0;

    for (; *s != '\0' && n + 1 < cap; s++) {
        if (*s != '\n') {
            out[n++] = *s;
        } else if (n > 0 && out[n - 1] != '-') {
            out[n++] = ' ';
        }
    }
    out[n] = '\0';
}

/* On the game's thread: the board's text is taken as printed, so the next button leaves. */
static void board_read(void *arg)
{
    u8 *proc = (u8 *)ui_game_proc();

    (void)arg;
    if (app_work(OV_BOARD) != NULL && proc != NULL && rd32(proc, PROC_STEP) == STEP_PRINT) {
        const u32 step = STEP_INPUT;

        memcpy(proc + PROC_STEP, &step, sizeof step);
    }
}

/* The map as the game puts it together, a/2/0/3's screen 3 over its screen 2: the DS shows them under an empty 3D layer,
 * which the picture of the screen has in the 3D's stand-in colour. What lies outside of its round corners goes. */
static const u8 *subway_map(void)
{
    static u8 *px;
    int x, y;

    if (!ui_dsmap_ready() || (px == NULL && (px = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL)) {
        return NULL;
    }
    memset(px, 255, (size_t)256 * 192 * 4);
    ui_dsmap_bg_live(px, 256, 192, "a/2/0/3", 1, 2, 0, 0, 0, -1);
    ui_dsmap_bg_live(px, 256, 192, "a/2/0/3", 1, 3, 0, 0, 0, -1);
    for (y = 0; y < 192; y++) {
        u8 *row = px + (size_t)y * 256 * 4;

        for (x = 0; x < 8 && (row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2]) == 0; x++) {
            row[x * 4 + 3] = 0;
        }
        for (x = 255; x > 247 && (row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2]) == 0; x--) {
            row[x * 4 + 3] = 0;
        }
    }
    return px;
}

static int picture_match(void)
{
    int which;

    return UI_THEME_PAGE(battle) && picture_work(&which) != NULL;
}

static void picture_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiBattle m;
    static UiImage picture;
    static char words[640];
    static u32 seen, opened;
    const char *name;
    UiPageHints was;
    int which = 0, tapped;
    u32 k;

    if (picture_work(&which) == NULL) {
        return;
    }
    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = in->frame;
    }
    seen = in->frame;
    was = m.hints;
    story_begin(&m, c, view, in, UI_STORY_PICTURE, in->frame - opened, which == OV_SUBWAY ? 0x3890D8u : which == OV_BOARD ? 0x2058A8u : 0x588840u);
    k = eidos_ui_keys_pressed();
    tapped = ui_page_hints_tapped(&was);
    if ((k & (BW_KEY_A | BW_KEY_B)) != 0 || tapped == 0 || eidos_ui_right_click() || (in->mouse.pressed && tapped == -1)) {
        if (which == OV_BOARD) {
            (void)eidos_ui_game_call(board_read, NULL);
        }
        ui_game_key(BW_KEY_B);
    }

    if (which == OV_BOARD) {
        const u8 *proc = (const u8 *)ui_game_proc(), *param = proc != NULL ? rdp(proc, PROC_PARAM) : NULL;
        const char *t = param != NULL ? ui_game_text(2, OWN(BANK_BOARDS), rd16(param, PB_BOARD) != 0u ? 1u : 0u) : NULL;

        joined(t != NULL ? t : "", words, sizeof words);
        m.part[0].label = "";
        m.part[0].text = words;
        m.n_part = 1;
    }
    name = which == OV_CERTIFICATE ? ui_game_line(3, OWN(BANK_TRIAL), TRIAL_RESULT) : ui_game_line(2, OWN(BANK_PLACES), which == OV_SUBWAY ? PLACE_SUBWAY : PLACE_TUBE);
    picture.w = 256;
    picture.h = 192;
    picture.rgba = which == OV_SUBWAY ? subway_map() : eidos_ui_screen(in, (bw_io_read16(0x04000304u) & 0x8000u) != 0u ? 0 : 1);        /* the main engine's */
    m.poster = picture.rgba != NULL ? &picture : NULL;
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    story_end(c, &m, name != NULL ? name : "");
}

const EidosUiRecipe picture_recipe = { "picture", picture_match, picture_run, NULL, 0 };
