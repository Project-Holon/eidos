/*
 * games/bw2/ui/sets/battle/studio.c -- what a Pokestar Studios film asks and
 * shows on the DS's lower screen while it is made: the line to say
 * (overlay 289, b_choice_main.c), two to four of them.
 *
 * The game waits for an answer for as long as it takes.  Its page is a task of
 * the battle, as the Bag and the party are; ours is drawn from that task's
 * work, and an answer is given to it as a touch or by its own cursor.
 */
#include "battle/battle.h"

#define CORE_CHOICE   0x178             /* BtlvCore.choice, a BChoiceParam     */
#define CHOICE_COUNT  0x08              /* BChoiceParam: how many, their words */
#define CHOICE_WORDS  0x0C
#define CHOICE_MOST   4
#define WORK_STEP     0xA4              /* BChoiceWork */
#define WORK_FLAGS    0xA8
#define WORK_CHOICE   0xB0
#define WORK_CURSOR   0xB4
#define FLAG_KEYS     2u                /* the game's cursor shows: a key acts at once */
#define STEP_FADE_OUT 200u
#define STUDIO_RGB    0xC573FFu         /* the studio's purple: reel.c */
#define SIG_LINE      0x21000000u

int film_made(void);
const UiBattle *film_page_now(void);

static const UiBattle *g_page;
static u32 g_page_frame;

/* The page drawn in this frame or the last one, NULL when none is there (engine/access). */
const UiBattle *film_page_now(void)
{
    return g_page != NULL && bw_input_frame_number() - g_page_frame <= 1u ? g_page : NULL;
}

static void draw(EidosUiCtx *c, EidosUiView *view, UiBattle *m)
{
    g_page = m;
    g_page_frame = bw_input_frame_number();
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
}

/* The task that asks, from the first frame to the one it leaves in. */
static u8 *line_work(const Bt *b)
{
    u8 *work = film_made() ? bt_find_task_work(b->eff, (u32)(uintptr_t)(b->core + CORE_CHOICE)) : NULL;

    return work != NULL && rd32(work, WORK_STEP) < STEP_FADE_OUT ? work : NULL;
}

static int line_match(void)
{
    Bt b;

    return UI_THEME_PAGE(battle) && bt_read(&b) && line_work(&b) != NULL;
}

static void line_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    /* the middle rows of the DS's buttons, for two, three and four lines (sTouchRects2 and on) */
    static const u8 k_row[3][CHOICE_MOST] = { { 56, 112 }, { 32, 80, 128 }, { 24, 64, 104, 144 } };
    static int clicked;
    const UiBattle *was;
    const u8 *asked;
    u8 *work;
    UiBattle *m;
    u32 flags, sig;
    int i, n, cur, taken, hovered = -1;
    Bt b;

    if (!bt_read(&b) || (work = line_work(&b)) == NULL) {
        return;
    }
    asked = b.core + CORE_CHOICE;
    n = ui_clamp((int)rd32(asked, CHOICE_COUNT), 2, CHOICE_MOST);
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    (void)bt_held_view(view);
    m = bt_page_begin(c, in, &b, UI_BTL_CHOICE);
    was = bt_page_was();
    if (m->in.age == 0u) {
        clicked = -1;
    }
    flags = rd32(work, WORK_FLAGS) | FLAG_KEYS;
    memcpy(work + WORK_FLAGS, &flags, sizeof flags);
    sig = SIG_LINE | rd32(work, WORK_STEP);
    taken = (int)rd32(work, WORK_CHOICE);
    cur = taken >= 0 ? taken : ui_clamp((int)rd32(work, WORK_CURSOR), 0, n - 1);
    m->n_row = n;
    for (i = 0; i < n; i++) {
        const int st = ui_spot_hit(&was->row[i].spot);
        char words[96];

        m->row[i].words = strbuf_text(rdp(asked, CHOICE_WORDS + 4 * i), words, sizeof words) ? bt_page_keep(words) : "";
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].rgb = STUDIO_RGB;
        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && taken < 0) {
            clicked = i;
            bt_tap_request(128, k_row[n - 2][i], sig, in->frame);
        }
    }
    if (taken < 0) {
        clicked = g_bt_pend ? clicked : -1;
        cur = clicked >= 0 ? clicked : hovered >= 0 && !eidos_ui_keys_lit() ? hovered : cur;
    }
    bt_page_cursor(m, cur, taken >= 0 || clicked >= 0);
    bt_tap_service(sig, in->frame);
    bt_page_hint(m, "A", "Choose");
    bt_page_hint(m, "Arrows", "Move");
    draw(c, view, m);
}

static const EidosUiRecipe line_recipe = { "film-line", line_match, line_run, NULL, 0 };

const EidosUiRecipe *const ui_recipes_studio[] = { &line_recipe };
const u32 ui_recipes_studio_count = 1;
