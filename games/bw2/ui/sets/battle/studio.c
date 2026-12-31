/*
 * games/bw2/ui/sets/battle/studio.c -- what a Pokestar Studios film asks and
 * shows on the DS's lower screen while it is made: the line to say
 * (overlay 289, b_choice_main.c), two to four of them, and what the command
 * SCENARIO opens (overlay 288, b_scenario_main.c): what the film is about, its
 * script, and the Pokemon of the other side.
 *
 * The game waits for an answer for as long as it takes.  Its pages are tasks of
 * the battle, as the Bag and the party are; ours are drawn from those tasks'
 * work.  A line is given to its task as a touch or by its own cursor, a
 * choice of the other page as a touch.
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
#define NAME_X        16                /* the DS's page of the script: where a scene's name begins, its middle row, the next one's */
#define NAME_Y        31
#define NAME_STEP     56
#define SIG_LINE      0x21000000u

extern s16 CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis);
extern u16 CLACT_GetActorAnimSeq(void *actor);
extern u16 CLACT_GetActorAnimIndex(void *actor);

int film_made(void);
const UiBattle *film_page_now(void);

static const UiBattle *g_page;
static u32 g_page_frame;

/* The page drawn in this frame or the last one, NULL when none is there (engine/access). */
const UiBattle *film_page_now(void)
{
    return g_page != NULL && bw_input_frame_number() - g_page_frame <= 1u ? g_page : NULL;
}

void film_page_set(const UiBattle *m);

/* A page of films.c. */
void film_page_set(const UiBattle *m)
{
    g_page = m;
    g_page_frame = bw_input_frame_number();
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

/* ---- SCENARIO ---- */

#define CORE_STORY    0x15C             /* BtlvCore.scenario, a BScenarioParam */
#define STORY_SCENE   0x10              /* BScenarioParam: the scene that is made, from 1 */
#define ST_STEP       0x140             /* BScenarioWork */
#define ST_SEQUENCE   0x144
#define ST_PAGE_STEP  0x150
#define ST_PAGE       0x154
#define ST_MARKER     0xE4              /* buttonActors[4] */
#define ST_FILM       0x16C
#define ST_SCRIPT_N   0x178
#define ST_CAST_AT    0x180
#define ST_CAST_N     0x184
#define ST_CAST       0x194             /* BScenarioMon[6]: species, sex, level, item, ability, two types, four moves, */
#define CAST_SIZE     0x3C              /* and their types                                                              */
#define SIG_STORY     0x22000000u
#define PAGE_INPUT    100u              /* PAGE_STEP_INPUT */

/* The page's texts (bank 0x162; a film's plot, title and mission by its number) and the films' own (0x13A and on), by this
 * game's own numbers (0x4000). */
#define TEXT_STORY    (0x4000 | 0x162)
#define TEXT_FILM     (0x4000 | 0x13A)
#define LINE_PLOT     0
#define LINE_TITLE    42
#define LINE_MISSION  83
#define LINE_TITLE_L  124               /* the labels */
#define LINE_PLOT_L   125
#define LINE_MISSION_L 126
#define LINE_SCRIPT_L 127
#define LINE_CAST_L   128
#define LINE_CAST_H   129               /* over the page of the costars */
#define LINE_ITEM_L   130
#define LINE_ABILITY_L 131
#define FILM_NAME     0                 /* "SCENARIO" */
#define FILM_SCENE    1                 /* "SCENE 01" and on */
#define FILM_ORDER    21                /* what each asks for */

/* The DS's buttons, their middles. */
typedef struct Button {
    u8 x, y;
} Button;
static const Button k_first = { 48, 174 }, k_second = { 152, 174 }, k_back = { 232, 172 }, k_prev = { 136, 172 }, k_next = { 176, 172 };

static u8 *story_work(const Bt *b)
{
    u8 *work = film_made() ? bt_find_task_work(b->eff, (u32)(uintptr_t)(b->core + CORE_STORY)) : NULL;

    return work != NULL && rd32(work, ST_STEP) < STEP_FADE_OUT ? work : NULL;
}

static int story_match(void)
{
    Bt b;

    return UI_THEME_PAGE(battle) && bt_read(&b) && story_work(&b) != NULL;
}

static const char *story_line(int bank, int line)
{
    char t[200];

    return msg_line(bank, (u32)line, t, sizeof t) ? bt_page_keep(t) : "";
}

static void story_part(UiBattle *m, const char *label, const char *text, int now)
{
    m->part[m->n_part].label = label;
    m->part[m->n_part].text = text;
    m->part[m->n_part].now = now;
    m->n_part++;
}

/* The tick beside the scene that is being made: the game's sprite, as it draws itself, goes and comes again. */
static void story_mark(const u8 *work, UiBattle *m, int scene)
{
    static const UiSheet sheet = { "a/1/0/0", 26, 10, 28, 40 };
    void *actor = rdp(work, ST_MARKER);
    int ox = 0, oy = 0;

    if (!gptr_ok(actor) || !ui_dsmap_shows(actor)) {
        return;
    }
    m->mark = ui_cell_picture(&sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), 4096, &ox, &oy);
    m->mark_x = (float)(CLACT_GetActorSurfacePosAxis(actor, 1, 0) + ox - NAME_X);
    m->mark_y = (float)(CLACT_GetActorSurfacePosAxis(actor, 1, 1) + oy - NAME_Y - NAME_STEP * ((scene - 1) & 1));
}

/* The script, `at` its page: ours are longer than the DS's, which has room for two scenes. */
static void story_script(const Bt *b, const u8 *work, UiBattle *m, int at)
{
    const int bank = TEXT_FILM + (int)rd32(work, ST_FILM), n = (int)rd32(work, ST_SCRIPT_N);
    int i;

    m->pages = (n + UI_STORY_ROWS - 1) / UI_STORY_ROWS;
    m->page = ui_clamp(at, 0, m->pages > 0 ? m->pages - 1 : 0);
    m->prev_off = m->page <= 0;
    m->next_off = m->page >= m->pages - 1;
    for (i = m->page * UI_STORY_ROWS; i < n && i < (m->page + 1) * UI_STORY_ROWS; i++) {
        story_part(m, story_line(bank, FILM_SCENE + i), story_line(bank, FILM_ORDER + i), i + 1 == (int)rd32(b->core + CORE_STORY, STORY_SCENE));
    }
}

/* Whose film it is: the Pokemon that plays for you. */
static void story_star(UiBattle *m)
{
    UiPageMon *w = &m->mon[0];

    w->status = UI_NO_VALUE;
    w->gender = 2;
    if (m->n_mine > 0) {
        w->name = m->mine[0].name;
        w->species = m->mine[0].species;
        w->form = m->mine[0].form;
        w->gender = m->mine[0].gender;
        w->shiny = m->mine[0].shiny;
        w->level = m->mine[0].level;
    }
}

static void story_cast(const u8 *work, UiBattle *m)
{
    const int at = ui_clamp((int)rd32(work, ST_CAST_AT), 0, 5);
    const u8 *q = work + ST_CAST + CAST_SIZE * at;
    UiPageMon *w = &m->mon[0];
    char t[64];
    int i;

    m->page = at;
    m->pages = (int)rd32(work, ST_CAST_N);
    m->chosen = 0;
    species_name((int)rd32(q, 0), t, sizeof t);
    w->name = bt_page_keep(t);
    w->species = (int)rd32(q, 0);
    w->gender = (int)rd32(q, 4);
    w->level = (int)rd32(q, 8);
    w->status = UI_NO_VALUE;
    w->icon = ui_mon_icon((u16)w->species, 0, w->gender, 0);
    w->icon2 = ui_mon_icon((u16)w->species, 0, w->gender, 1);
    m->type[0] = kit_type((int)rd32(q, 0x14));
    m->type[1] = rd32(q, 0x18) != rd32(q, 0x14) ? kit_type((int)rd32(q, 0x18)) : UI_NO_VALUE;
    story_part(m, story_line(TEXT_STORY, LINE_ABILITY_L), story_line(MSG_ABILITY, (int)rd32(q, 0x10)), 0);
    story_part(m, story_line(TEXT_STORY, LINE_ITEM_L), story_line(MSG_ITEM, (int)rd32(q, 0x0C)), 0);
    for (i = 0; i < 4; i++) {
        const int move = (int)rd32(q, 0x1C + 4 * i);

        m->cast[i].words = move != 0 && bt_move_name(move, t, sizeof t) ? bt_page_keep(t) : "";
        m->cast[i].right = "";
        m->cast[i].type = move != 0 ? kit_type((int)rd32(q, 0x2C + 4 * i)) : UI_NO_VALUE;
        m->cast[i].empty = move == 0;
    }
}

static void story_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static int cur, page = -1, taken, script_at;
    static char clock[8];
    UiPageTop top;
    const Button *row[2], *tap = NULL;
    const UiBattle *was;
    UiBattle *m;
    const u8 *work;
    u32 keys, sig;
    int i, film, new_page, hovered = -1;
    Bt b;

    if (!bt_read(&b) || (work = story_work(&b)) == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    (void)bt_held_view(view);
    m = bt_page_begin(c, in, &b, UI_BTL_STORY);
    was = bt_page_was();
    film = (int)rd32(work, ST_FILM);
    new_page = (int)rd32(work, ST_PAGE);
    if (m->in.age == 0u) {
        page = -1;
    }
    if (new_page != page) {             /* back on the first page the cursor is on the one it comes from */
        cur = page == UI_STORY_CAST && new_page == UI_STORY_ABOUT ? 1 : 0;
        page = new_page;
        taken = -1;
        script_at = ui_clamp((int)rd32(b.core + CORE_STORY, STORY_SCENE) - 1, 0, 40) / UI_STORY_ROWS;
    }
    m->story = page;
    m->part_title = story_line(TEXT_STORY, LINE_TITLE_L);
    m->film = story_line(TEXT_STORY, LINE_TITLE + film);
    m->title = page == UI_STORY_CAST ? story_line(TEXT_STORY, LINE_CAST_H) : story_line(TEXT_FILM + film, FILM_NAME);
    ui_page_top(&top, m->title, "", clock, (int)sizeof clock);
    m->clock = top.clock;
    m->clock_colon = top.colon;
    if (page == UI_STORY_CAST) {
        story_cast(work, m);
    } else {
        story_star(m);
    }
    if (page == UI_STORY_SCRIPT) {
        story_script(&b, work, m, script_at);
        story_mark(work, m, (int)rd32(b.core + CORE_STORY, STORY_SCENE));
    } else if (page == UI_STORY_ABOUT) {
        story_part(m, story_line(TEXT_STORY, LINE_PLOT_L), story_line(TEXT_STORY, LINE_PLOT + film), 0);
        story_part(m, story_line(TEXT_STORY, LINE_MISSION_L), story_line(TEXT_STORY, LINE_MISSION + film), 0);
    }
    /* its rows: the other pages */
    m->n_row = 0;
    if (page != UI_STORY_SCRIPT) {
        row[m->n_row] = &k_first;
        m->row[m->n_row++].words = story_line(TEXT_STORY, LINE_SCRIPT_L);
    }
    if (page != UI_STORY_CAST) {
        row[m->n_row] = page == UI_STORY_ABOUT ? &k_second : &k_first;
        m->row[m->n_row++].words = story_line(TEXT_STORY, LINE_CAST_L);
    }

    eidos_ui_take_keys(BW_KEY_A | BW_KEY_B | BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (taken >= 0 && !g_bt_pend && rd32(work, ST_PAGE_STEP) == PAGE_INPUT) {
        taken = -1;                     /* (the game did not take it: it still asks) */
    }
    keys = taken < 0 ? eidos_ui_keys_pressed() : 0u;
    if ((keys & (BW_KEY_UP | BW_KEY_DOWN)) != 0) {
        cur = (cur + ((keys & BW_KEY_UP) ? m->n_row - 1 : 1)) % m->n_row;
        eidos_ui_sound(0x548);          /* SEQ_SE_SELECT1, as the game's cursor here */
    }
    for (i = 0; i < m->n_row; i++) {
        const int st = ui_spot_hit(&was->row[i].spot);

        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].rgb = STUDIO_RGB;
        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && taken < 0) {
            cur = taken = i;
            tap = row[i];
        }
    }
    if (hovered >= 0 && taken < 0 && !eidos_ui_keys_lit()) {
        cur = hovered;
    }
    if (tap == NULL && (keys & BW_KEY_A) != 0) {
        taken = cur;
        tap = row[cur];
    }
    if (tap == NULL && taken < 0 && ((keys & BW_KEY_B) != 0 || eidos_ui_right_click())) {
        taken = m->n_row;               /* (no row: the way back) */
        tap = &k_back;
    }
    for (i = 0; i < 2 && m->pages > 1; i++) {
        const int off = i == 0 ? m->prev_off : m->next_off;

        if (tap == NULL && taken < 0 && !off
            && ((keys & (i == 0 ? BW_KEY_LEFT : BW_KEY_RIGHT)) != 0 || (ui_spot_hit(i == 0 ? &was->prev : &was->next) & EIDOS_UI_CLICK))) {
            if (page == UI_STORY_CAST) {
                tap = i == 0 ? &k_prev : &k_next;
            } else {
                script_at = m->page + (i == 0 ? -1 : 1);
                eidos_ui_sound(0x548);
            }
        }
    }
    sig = SIG_STORY | rd32(work, ST_SEQUENCE) << 16 | rd32(work, ST_PAGE_STEP) << 6 | rd32(work, ST_CAST_AT);
    if (tap != NULL) {
        bt_tap_request(tap->x, tap->y, sig, in->frame);
    }
    bt_page_cursor(m, cur, taken >= 0 && taken < m->n_row);
    bt_tap_service(sig, in->frame);
    bt_page_hint(m, "A", "Choose");
    bt_page_hint(m, "B", "Back");
    bt_page_hint(m, "Arrows", "Move");
    draw(c, view, m);
}

static const EidosUiRecipe story_recipe = { "film-scenario", story_match, story_run, NULL, 0 };
static const EidosUiRecipe line_recipe = { "film-line", line_match, line_run, NULL, 0 };

const EidosUiRecipe *const ui_recipes_studio[] = { &line_recipe, &story_recipe };
const u32 ui_recipes_studio_count = 2;
