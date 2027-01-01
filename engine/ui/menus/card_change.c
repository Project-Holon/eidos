/*
 * engine/ui/menus/card_change.c -- the Trainer class, the nature and the
 * greeting on the front of the player's own card (UiCardChange,
 * pages/card.h).  START begins it and UP and DOWN go through the three; a
 * press on one of them does the same as A.
 *
 * The game's viewer writes its profile back into the save when the card
 * closes (VIEWER_MAIN_Delete), so a class or a nature chosen here goes into
 * the profile.  The greeting is the game's own page of words: it opens for a
 * tap on the greeting.
 */

#include "g3d.h"
#include "menus.h"
#include "../theme_pages.h"
#include "card_page.h"
#include "../spoken.h"

/* TrainerCardProfile (src/game/ov010/field_event_types.h) */
#define TC_STYLE    0x04u       /* bit 1 the sex, bit 5: another player's card */
#define STYLE_GIRL  0x02u
#define STYLE_OTHER 0x20u
#define TC_CLASS    0x06u       /* 0 to 7 a boy's, 8 to 15 a girl's */
#define TC_NATURE   0x48u

#define CLASSES 8
#define NATURES 25
#define ROWS    8               /* of a list at once */

/* The greeting's place on the lower screen (the touch table of ov111 VIEWER_MAIN_HandleInput, row 9). */
#define WORDS_X 128
#define WORDS_Y 135

extern void *GAME_DATA_GetTrainerCardSign(void *gameData) MN_WEAK;
extern void *TRCARD_SIGN_SetSeenBefore(void *sign) MN_WEAK;
extern u32   CURSOR_MOVE_GetTableKind(u32 x) MN_WEAK;

static struct {
    int on, cur;                /* the three, with the keys */
    int open;                   /* UI_CHANGE_CLASS or UI_CHANGE_NATURE, or -1 */
    int at, first, n;           /* the open list */
    u32 cur_at;
    u32 seen;
} g_change;

static CardUiFocus g_focus;
static u32 g_focus_frame;

int card_change_focus(CardUiFocus *out)
{
    if (g_focus.page == 0 || bw_input_frame_number() - g_focus_frame > 2u) {
        return 0;
    }
    *out = g_focus;
    return 1;
}

static u32 class_base(const CardInfo *ci)
{
    return (rd8(ci->prof, TC_STYLE) & STYLE_GIRL) != 0u ? CLASSES : 0u;
}

int card_changing(void)
{
    return g_change.on || g_change.open >= 0;
}

static void list_open(const CardInfo *ci, int what, u32 frame)
{
    const u32 view = rd8(ci->prof, TC_CLASS) - class_base(ci);

    g_change.open = what;
    g_change.n = what == UI_CHANGE_CLASS ? CLASSES : NATURES;
    g_change.at = what == UI_CHANGE_CLASS ? (int)(view % CLASSES) : (int)(rd32(ci->prof, TC_NATURE) % NATURES);
    g_change.first = ui_clamp(g_change.at - ROWS / 2, 0, g_change.n - ROWS);
    g_change.cur_at = frame;
    eidos_ui_sound(0x54C);
}

static void list_choose(const CardInfo *ci)
{
    if (g_change.open == UI_CHANGE_CLASS) {
        void *gd = game_data();
        void *sign = gd != NULL && GAME_DATA_GetTrainerCardSign != NULL ? GAME_DATA_GetTrainerCardSign(gd) : NULL;

        ((u8 *)ci->prof)[TC_CLASS] = (u8)(class_base(ci) + (u32)g_change.at);
        if (sign != NULL && TRCARD_SIGN_SetSeenBefore != NULL) {
            (void)TRCARD_SIGN_SetSeenBefore(sign);      /* until then the card says "PKMN Trainer" */
        }
    } else {
        wr32(ci->prof, TC_NATURE, (u32)g_change.at);
    }
    g_change.open = -1;
    eidos_ui_sound(0x54C);
}

static void list_move(int to, u32 frame)
{
    to = ui_clamp(to, 0, g_change.n - 1);
    if (to == g_change.at) {
        return;
    }
    g_change.at = to;
    g_change.first = ui_clamp(g_change.first, to - ROWS + 1, to);
    g_change.cur_at = frame;
    eidos_ui_sound(0x548);
}

static void list_fill(UiAnswers *a, const CardInfo *ci, u32 frame)
{
    static char words[NATURES][48];
    static int made = -1;
    static const char *longest;
    int i, wide = -1;

    if (made != g_change.open) {
        made = g_change.open;
        for (i = 0; i < g_change.n; i++) {
            const char *t = g_change.open == UI_CHANGE_NATURE ? card_nature((u32)i)
                          : card_class_name(CURSOR_MOVE_GetTableKind != NULL ? CURSOR_MOVE_GetTableKind(class_base(ci) + (u32)i) : 0u);

            snprintf(words[i], sizeof words[i], "%s", t != NULL ? t : "");
            if (ui_text_w(words[i], UI_FONT_LARGE) > wide) {
                wide = ui_text_w(words[i], UI_FONT_LARGE);
                longest = words[i];
            }
        }
    }
    if (g_change.open < 0) {
        a->n = a->total = 0;
        return;
    }
    a->n = ROWS;
    a->total = g_change.n;
    a->first = g_change.first;
    a->cur = g_change.at - g_change.first;
    a->cur_age = frame - g_change.cur_at;
    a->press_age = UI_NEVER;
    a->longest = longest;
    for (i = 0; i < ROWS; i++) {
        a->label[i] = words[g_change.first + i];
        a->icon[i] = NULL;
    }
}

static void hint(UiCardPage *m, const char *key, const char *what)
{
    UiPageHint *h = &m->hints.hint[m->hints.n++];

    h->key = key;
    h->what = ui_tr(what);
    h->off = 0;
}

/* Publish the same selection and labels that the card is about to show. */
static void change_focus(const UiCardPage *m, const CardInfo *ci)
{
    const UiCardChange *g = &m->change;
    const char *labels[] = { "Trainer Class", "Nature", "Greeting" };

    g_focus = (CardUiFocus){0};
    if (g_change.open >= 0 && g->ask.n > 0) {
        g_focus.page = g_change.open == UI_CHANGE_CLASS ? CARD_UI_CLASS : CARD_UI_NATURE;
        g_focus.title = labels[g_change.open];
        g_focus.label = g->ask.label[g->ask.cur];
        g_focus.row = g->ask.first + g->ask.cur;
        g_focus.count = g->ask.total;
    } else if (g->on) {
        const char *values[] = { m->top.right, card_nature(rd32(ci->prof, TC_NATURE)), m->words };

        g_focus.page = CARD_UI_CHANGE;
        g_focus.title = "CUSTOMIZE";
        g_focus.label = labels[g_change.cur];
        g_focus.value = values[g_change.cur];
        g_focus.row = g_change.cur;
        g_focus.count = UI_CHANGE_KINDS;
    }
    g_focus_frame = bw_input_frame_number();
}

/* Before the page is drawn, after its own hints. */
void card_change_fill(UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in, int still_front)
{
    UiCardChange *g = &m->change;
    int i;

    if (in->frame - g_change.seen > 2u) {
        memset(&g_change, 0, sizeof g_change);
        g_change.open = -1;
    }
    g_change.seen = in->frame;
    g->can = still_front && ci->kind == CK_CARD && (rd8(ci->prof, TC_STYLE) & STYLE_OTHER) == 0u;
    if (!g->can) {
        g_change.on = 0;
        g_change.open = -1;
    }
    g->on = g_change.on;
    g->cur = g_change.on || g_change.open >= 0 ? g_change.cur : -1;
    for (i = 0; g->cur < 0 && g->can && i < UI_CHANGE_KINDS; i++) {
        if ((ui_spot_hit(&g->spot[i]) & EIDOS_UI_HOVER) != 0) {
            g->cur = i;
        }
    }
    list_fill(&g->ask, ci, in->frame);
    change_focus(m, ci);
    if (g_change.open >= 0) {
        m->hints.n = 0;
        hint(m, "Up Down", "Move");
        hint(m, "A", "Choose");
        hint(m, "B", "Back");
    } else if (g_change.on) {
        m->hints.n = 0;
        hint(m, "Up Down", "Move");
        hint(m, "A", "Change");
        hint(m, "B", "Done");
    }
}

static void press(const CardInfo *ci, int which, u32 frame)
{
    g_change.cur = which;
    if (which == UI_CHANGE_WORDS) {
        g_change.on = 0;
        tap(WORDS_X, WORDS_Y);
    } else {
        list_open(ci, which, frame);
    }
}

static void list_input(UiAnswers *a, const CardInfo *ci, u32 edge, u32 frame)
{
    int i;

    if (eidos_ui_right_click() || (edge & BW_KEY_B) != 0u) {
        g_change.open = -1;
        eidos_ui_sound(0x551);
        return;
    }
    if ((edge & BW_KEY_A) != 0u) {
        list_choose(ci);
        return;
    }
    for (i = 0; i < a->n; i++) {
        const int hit = ui_spot_hit(&a->spot[i]);

        if ((hit & EIDOS_UI_CLICK) != 0) {
            g_change.at = a->first + i;
            list_choose(ci);
            return;
        }
        if ((hit & EIDOS_UI_HOVER) != 0 && eidos_ui_hover_live()) {
            list_move(a->first + i, frame);
        }
    }
    if ((edge & (BW_KEY_UP | BW_KEY_DOWN)) != 0u) {
        list_move(g_change.at + ((edge & BW_KEY_DOWN) != 0u ? 1 : -1), frame);
    }
    i = -eidos_ui_wheel(ui_spot_box(&a->panel));
    i -= (ui_spot_hit(&a->up) & EIDOS_UI_CLICK) != 0;
    i += (ui_spot_hit(&a->down) & EIDOS_UI_CLICK) != 0;
    if (i != 0) {
        g_change.first = ui_clamp(g_change.first + i, 0, g_change.n - ROWS);
        list_move(ui_clamp(g_change.at, g_change.first, g_change.first + ROWS - 1), frame);
    }
}

/* After the page is drawn.  1: the input was the change's. */
int card_change_input(UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in)
{
    UiCardChange *g = &m->change;
    const u32 all = BW_KEY_A | BW_KEY_B | BW_KEY_X | BW_KEY_Y | BW_KEY_START | BW_KEY_SELECT | BW_KEY_L | BW_KEY_R
                  | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_UP | BW_KEY_DOWN;
    const u32 edge = eidos_ui_keys_pressed();
    int i;

    if (!g->can || g->spot[UI_CHANGE_CLASS].r.w <= 0) {     /* (a theme that does not show the three) */
        g_change.on = 0;
        g_change.open = -1;
        return 0;
    }
    eidos_ui_take_keys(card_changing() ? all : BW_KEY_START);
    if (card_changing()) {
        (void)ui_page_hints_input(&m->hints);
    }
    if (g_change.open >= 0) {
        list_input(&g->ask, ci, edge, in->frame);
        return 1;
    }
    for (i = 0; i < UI_CHANGE_KINDS; i++) {
        const int hit = ui_spot_hit(&g->spot[i]);

        if ((hit & EIDOS_UI_CLICK) != 0) {
            press(ci, i, in->frame);
            return 1;
        }
        if (g_change.on && (hit & EIDOS_UI_HOVER) != 0 && eidos_ui_hover_live()) {
            g_change.cur = i;
        }
    }
    if (!g_change.on) {
        if ((edge & BW_KEY_START) == 0u) {
            return 0;
        }
        g_change.on = 1;
        g_change.cur = UI_CHANGE_CLASS;
        eidos_ui_sound(0x54C);
        return 1;
    }
    if (eidos_ui_right_click() || (edge & (BW_KEY_B | BW_KEY_START)) != 0u) {
        g_change.on = 0;
        eidos_ui_sound(0x551);
    } else if ((edge & BW_KEY_A) != 0u) {
        press(ci, g_change.cur, in->frame);
    } else if ((edge & (BW_KEY_UP | BW_KEY_DOWN)) != 0u) {
        const int to = ui_clamp(g_change.cur + ((edge & BW_KEY_DOWN) != 0u ? 1 : -1), 0, UI_CHANGE_KINDS - 1);

        if (to != g_change.cur) {
            g_change.cur = to;
            eidos_ui_sound(0x548);
        }
    }
    return 1;
}
