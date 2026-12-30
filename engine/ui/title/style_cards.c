/*
 * engine/ui/title/style_cards.c -- the pages on the style chooser's cards
 * (style_cards.h).
 */

#include <math.h>

#include "title.h"
#include "ui_styles.h"
#include "style_cards.h"
#include "fine.h"
#include "../core/core.h"
#include "../party/party.h"
#include "../bag.h"
#include "../../access/hooks.h"
#include "plat_thread.h"

#define STYLES EIDOS_UI_STYLE_COUNT
#define STAND  600u             /* a page's age: everything on it has come */
#define HOLD   240              /* the frames a page shows ... */
#define FADE   14               /* ... and those of the change to the next */
#define SETTLED 28              /* on from its preparation to its drawing: past 30 a page takes it for a new opening */
#define OPENING 16              /* the frames of the change from the menu to the chooser */
#define PATIENCE 120            /* frames a picture of the game may take to load */
#define DOWN_PIXELS 400000      /* of the canvas brought down in a frame, whatever the window's size */

/* backdrop.c: the moving floor behind the title menu, small, of a game that has no scene there */
extern void title_backdrop_small(EidosUiCtx *c, int x, int y, int w, int h) TT_WEAK;
extern void title_backdrop_small_drop(void) TT_WEAK;
extern int bw_battle_beside(void (*fn)(void *arg), void *arg) TT_WEAK;
extern const char *bt_prompt_for(const char *name, char *buf, int cap) TT_WEAK;
extern void field_menu_label(int id, char *out, int cap) TT_WEAK;

/* The place's pictures, made beside the game. */
typedef struct Ground {
    WorldCard card;
    int (*draw)(WorldCard *k);
    int done, left;             /* left: nobody waits for it any more (both under the shared lock) */
} Ground;

typedef struct Shown {
    u8 *px;
    int none;                   /* this style has no such page, or it cannot be drawn */
} Shown;

/* What a card shows when that is no page as it is: on its way to the next one, or dimmed.  Made when it changes. */
typedef struct Face {
    u32 *px;
    const u8 *from, *to;        /* what it was made of */
    int t, in, shade;
} Face;

static struct {
    int open, w, h;             /* a card's pixels                             */
    float k;                    /* a card's pixels to a dot of the page        */
    Shown pic[STYLE_PAGES][STYLES];
    Face face[STYLES];
    float place[STYLES][2];     /* the title's scene behind each style's menu  */
    int at, next;               /* what the cards show; next -1: it stays      */
    int frames;
    int wait, in;               /* the chooser's own change is over; the cards' way in */
    int loaded, waited;         /* the pictures of the game asked for ahead    */
    int hp[7], type1, type2;    /* of the party and the foe; the first one's   */
    int shown, style;           /* the page at work                            */
    enum { REST, PREPARE, DRAW, DOWN } pass;
    int tries;                  /* of its preparation                          */
    u8 *down;                   /* the card's picture of it, made so far to .. */
    int down_y;                 /* .. this row                                 */
    int left;                   /* the world's way to the left on it, in dots  */
    Ground *ground;
    int ground_state;           /* 0 not asked for, 1 at work, 2 there, 3 none */
    unsigned long long from;
} g;
static EidosUiCanvas g_canvas;

static const char *const k_id[STYLES] = { EIDOS_UI_STYLES(EIDOS_UI_STYLE_ID) };

int style_cards_there(void)
{
    return eidos_ui_game_style_sample != NULL;
}

int style_cards_upright(int w, int h)
{
    return w * 6 < h * 7;               /* (a 5:4 window is none) */
}

void style_cards_page(int W, int H, int *w, int *h)
{
    *w = style_cards_upright(W, H) ? 640 : W;
    *h = style_cards_upright(W, H) ? 360 : H;
}

static void say(const char *what, int style, unsigned long long from)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_TITLE_DEBUG") != NULL;
    }
    if (on) {
        size_t held = 0;
        int i, j;

        for (i = 0; i < STYLE_PAGES; i++) {
            for (j = 0; j < STYLES; j++) {
                held += g.pic[i][j].px != NULL ? (size_t)g.w * (size_t)g.h * 4u : 0u;
            }
        }
        if (g_canvas.rgba != NULL) {
            held += (size_t)g_canvas.w * (size_t)g_canvas.h * 4u * (size_t)(g_canvas.sub * g_canvas.sub);
        }
        for (j = 0; j < STYLES; j++) {
            held += g.face[j].px != NULL ? (size_t)g.w * (size_t)g.h * 4u : 0u;
        }
        if (g.ground_state == 2) {
            held += (size_t)(2 * g.w + 2 * g.ground->card.side) * (size_t)g.h * 4u;
            held += g.ground->card.blurred != NULL ? (size_t)(g.w + 2 * g.ground->card.side) * (size_t)g.h * 4u : 0u;
        }
        fprintf(stderr, "eidos: style cards: %s%s%s: %.2f ms, %u KB held\n", what, style >= 0 ? ", " : "",
                style >= 0 ? k_id[style] : "", (double)(bw_clock_ns() - from) / 1e6, (unsigned)(held / 1024u));
    }
}

/* ---- the place ---- */

static void ground_free(Ground *q)
{
    free(q->card.hero.rgba);
    free(q->card.own.rgba);
    free(q->card.foe.rgba);
    free(q->card.field);
    free(q->card.blurred);
    free(q->card.battle);
    free(q);
}

static void ground_main(void *arg)
{
    Ground *q = (Ground *)arg;
    int left;

    (void)q->draw(&q->card);
    bw_shared_lock();
    q->done = 1;
    left = q->left;
    bw_shared_unlock();
    if (left) {
        ground_free(q);
    }
}

static void ground_drop(void)
{
    Ground *q = g.ground;
    int done;

    g.ground = NULL;
    g.ground_state = 0;
    if (q == NULL) {
        return;
    }
    bw_shared_lock();
    done = q->done;
    q->left = 1;
    q->card.stop = 1;
    bw_shared_unlock();
    if (done) {
        ground_free(q);
    }
}

static WorldCardFigure figure_of(const UiImage *im)
{
    WorldCardFigure f = { 0 };

    if (im != NULL && im->rgba != NULL && (f.rgba = (u8 *)malloc((size_t)im->w * (size_t)im->h * 4u)) != NULL) {
        memcpy(f.rgba, im->rgba, (size_t)im->w * (size_t)im->h * 4u);
        f.w = im->w;
        f.h = im->h;
    }
    return f;
}

/* The player's own picture on the field, facing the way they stand (0 down, 1 up, 2 left, 3 right). */
static const UiImage *hero_picture(const UiStyleSample *s)
{
    static const int dir[4] = { 1, 2, 0, 3 };
    AvatarLook plain;

    memset(&plain, 0, sizeof plain);
    plain.body = (u8)s->girl;
    return ui_overworld_look(&plain, dir[(s->facing / 90) & 3], -1);
}

static void ground_ask(const UiStyleSample *s)
{
    Ground *q;
    int ox, oy;

    if (s->place == NULL || bw_battle_beside == NULL || !bw_thread_beside()
        || (q = (Ground *)calloc(1, sizeof *q)) == NULL) {
        g.ground_state = 3;
        return;
    }
    q->draw = s->place;
    q->card.zone = (unsigned)s->zone;
    q->card.px = s->px;
    q->card.pz = s->pz;
    q->card.facing = s->facing;
    q->card.season = s->season;
    q->card.hour = s->hour;
    q->card.w = g.w;
    q->card.h = g.h;
    q->card.side = g.w * 3 / 8;
    q->card.want_blurred = s->blurred != NULL;
    q->card.hero = figure_of(hero_picture(s));
    q->card.own = figure_of(ui_mon_front_form_anim(s->party[0].species, 0, s->party[0].gender | UI_MON_BACK, 0, 0, &ox, &oy));
    q->card.foe = figure_of(ui_mon_front_form_anim(s->foe.species, 0, s->foe.gender, 0, 0, &ox, &oy));
    q->card.own.species = s->party[0].species;
    q->card.own.back = 1;
    q->card.own.female = s->party[0].gender == 1;
    q->card.foe.species = s->foe.species;
    q->card.foe.female = s->foe.gender == 1;
    g.from = bw_clock_ns();
    if (!bw_battle_beside(ground_main, q)) {
        ground_free(q);                 /* (a map is being built: the next frame asks again) */
        return;
    }
    g.ground = q;
    g.ground_state = 1;
    say("the place is being made", -1, g.from);
}

static void ground_look(void)
{
    int done;

    bw_shared_lock();
    done = g.ground->done;
    bw_shared_unlock();
    if (done) {
        const WorldCard *k = &g.ground->card;

        g.ground_state = k->field != NULL && k->battle != NULL && (!k->want_blurred || k->blurred != NULL) ? 2 : 3;
        say(g.ground_state == 2 ? "the place" : "the place could not be made", -1, g.from);
    }
}

/* ---- the made-up play ---- */

/* The most HP of an average one of its kind (its record's base HP). */
static int most_hp(const UiStyleSampleMon *p)
{
    BwArcFile arc;
    u8 base = 50;

    if (bw_arc_open(&arc, "a/0/1/6") == 0) {
        (void)bw_arc_read_member(&arc, p->species, &base, 1);
        bw_arc_close(&arc);
    }
    return (2 * base + 15) * p->level / 100 + p->level + 10;
}

/* One picture of the game a frame, so that no page has to wait for all of its own.  1: they are all there. */
static int load_ahead(const UiStyleSample *s)
{
    const int i = g.loaded;
    int ox, oy, there = 1;

    if (i < 12) {
        const UiStyleSampleMon *p = &s->party[i / 2];

        if ((i & 1) == 0) {
            g.hp[i / 2] = most_hp(p);
        }
        there = p->species == 0 || ui_mon_icon(p->species, 0, p->gender, i & 1) != NULL;
    } else if (i < 12 + UI_SAMPLE_ITEMS) {
        there = s->item[i - 12].id == 0 || ui_item_icon(s->item[i - 12].id) != NULL;
    } else if (i == 12 + UI_SAMPLE_ITEMS) {
        there = ui_mon_front_form_anim(s->party[0].species, 0, s->party[0].gender, 0, 0, &ox, &oy) != NULL;
    } else if (i == 13 + UI_SAMPLE_ITEMS) {
        there = ui_mon_front_form_anim(s->party[0].species, 0, s->party[0].gender | UI_MON_BACK, 0, 0, &ox, &oy) != NULL;
    } else if (i == 14 + UI_SAMPLE_ITEMS) {
        there = ui_mon_front_form_anim(s->foe.species, 0, s->foe.gender, 0, 0, &ox, &oy) != NULL;
    } else if (i == 15 + UI_SAMPLE_ITEMS) {
        there = hero_picture(s) != NULL;
        g.hp[6] = most_hp(&s->foe);
        ui_species_form_types(s->party[0].species, 0, &g.type1, &g.type2);
        g.type2 = g.type2 == g.type1 ? UI_NO_VALUE : kit_type(g.type2);
        g.type1 = kit_type(g.type1);
    } else {
        return 1;
    }
    if (!there && g.waited == PATIENCE) {
        say("a picture of the game did not come", -1, g.from);
    }
    if (there || ++g.waited > PATIENCE) {
        g.loaded++;
        g.waited = 0;
    }
    return 0;
}

static void page_mon(UiPageMon *m, const UiStyleSampleMon *p, char *name, int cap)
{
    const UiStyleSample *s = eidos_ui_game_style_sample();

    memset(m, 0, sizeof *m);
    name[0] = '\0';
    m->name = name;
    m->status = UI_NO_VALUE;
    m->gender = 2;
    if (p->species == 0) {
        return;
    }
    (void)ui_species_name(p->species, name, cap);
    m->species = p->species;
    m->gender = p->gender;
    m->level = p->level;
    m->maxhp = g.hp[p == &s->foe ? 6 : p - s->party];
    m->hp = ui_clamp(m->maxhp * p->hp / 100, 1, m->maxhp);
    m->icon = ui_mon_icon(p->species, 0, p->gender, 0);
    m->icon2 = ui_mon_icon(p->species, 0, p->gender, 1);
}

static void page_in(const EidosUiCtx *c, UiPageIn *in)
{
    ui_page_in(c, eidos_ui_frame_in(), in);
    in->age = STAND;
    in->closing = UI_NEVER;
    if (g.pass == DRAW) {
        in->frame += SETTLED;           /* (a page that moves from one state to the next by the clock has arrived) */
    }
}

static void clock_words(const UiStyleSample *s, char *out, int cap)
{
    snprintf(out, (size_t)cap, "%02d:%02d", s->hour, s->minute);
}

static char g_name[6][40];

static void draw_menu(EidosUiCtx *c, const UiStyleSample *s)
{
    static UiFieldMenu m;
    static UiFieldBar b;
    static char label[6][40], clock[8];
    static const u8 id[6] = { 2, 1, 3, 4, 5, 6 }, kind[6] = { UI_ENTRY_DEX, UI_ENTRY_POKEMON, UI_ENTRY_BAG, UI_ENTRY_CARD,
                                                              UI_ENTRY_SAVE, UI_ENTRY_OPTIONS };
    int i;

    if (g.pass == PREPARE && g.tries == 0) {
        memset(&m, 0, sizeof m);
        memset(&b, 0, sizeof b);
    }
    page_in(c, &m.in);
    m.n = 6;
    for (i = 0; i < 6; i++) {
        field_menu_label(id[i], label[i], (int)sizeof label[i]);
        if (kind[i] == UI_ENTRY_CARD) {
            snprintf(label[i], sizeof label[i], "%s", s->player);
        }
        m.entry[i].kind = kind[i];
        m.entry[i].place = i;
        m.entry[i].label = label[i];
    }
    m.cur = 1;
    m.cur_age = STAND;
    m.press_age = UI_NEVER;
    for (i = m.n_mon = 0; i < 6; i++) {
        if (s->party[i].species != 0) {
            page_mon(&m.mon[m.n_mon], &s->party[i], g_name[i], (int)sizeof g_name[i]);
            m.n_mon++;
        }
    }
    m.hints.n = 0;
    ui_page_hint(&m.hints, "B", ui_tr("Close"));
    ui_page_hint(&m.hints, "A", ui_tr("Open"));
    ui_page_hint(&m.hints, ui_page_list_arrows(), ui_tr("Move"));
    m.hints.right = ui_tr("Title screen");
    m.hints.right_button = 1;
    ui_theme_pages()->field_menu(c, &m);

    if (ui_theme_pages()->field_bar != NULL) {
        page_in(c, &b.in);
        b.place = b.place_before = title_place_name(s->zone, tt_white());
        b.place_mix = 256;
        clock_words(s, clock, (int)sizeof clock);
        b.clock = clock;
        b.colon = 1;
        for (i = 0; i < UI_BAR_BUTTONS; i++) {
            b.button[i].key = "";
            b.button[i].shown = i != UI_BAR_TRACKER;
        }
        b.button[UI_BAR_GEAR].label = ui_tr("C-GEAR");
        b.button[UI_BAR_ITEM].label = ui_tr("Item");
        b.button[UI_BAR_ITEM].key = "Y";
        b.button[UI_BAR_MENU].label = ui_tr("Menu");
        b.button[UI_BAR_MENU].key = "X";
        b.button[UI_BAR_TRACKER].label = ui_tr("Tracker");
        b.lamp[UI_LAMP_INFRARED].name = ui_tr("IR");
        b.lamp[UI_LAMP_ONLINE].name = ui_tr("ONLINE");
        b.lamp[UI_LAMP_WIRELESS].name = ui_tr("WIRELESS");
        b.battery = 3;
        ui_theme_pages()->field_bar(c, &b);
    }
}

static void battle_mon(UiBattleMon *m, const UiStyleSampleMon *p, char *name, int cap)
{
    UiPageMon v;

    page_mon(&v, p, name, cap);
    memset(m, 0, sizeof *m);
    m->name = v.name;
    m->species = v.species;
    m->gender = v.gender;
    m->level = v.level;
    m->hp = v.hp;
    m->maxhp = v.maxhp;
    m->status = UI_NO_VALUE;
    m->icon = v.icon;
    m->icon2 = v.icon2;
}

static void draw_battle(EidosUiCtx *c, const UiStyleSample *s)
{
    static UiBattle m;
    static char foe[40], prompt[96];
    static const char *const word[4] = { "FIGHT", "BAG", "POK\xC3\x89MON", "RUN" };
    int i;

    if (g.pass == PREPARE && g.tries == 0) {
        memset(&m, 0, sizeof m);
    }
    page_in(c, &m.in);
    m.state = m.state_before = UI_BTL_COMMAND;
    m.form = UI_BTL_SINGLE;
    m.n_foe = m.n_mine = 1;
    battle_mon(&m.foe[0], &s->foe, foe, (int)sizeof foe);
    m.foe[0].caught = 1;
    battle_mon(&m.mine[0], &s->party[0], g_name[0], (int)sizeof g_name[0]);
    m.mine[0].chooses = 1;
    m.mine[0].exp = 2;
    m.mine[0].expmax = 5;
    m.balls_age[0] = m.balls_age[1] = STAND;
    m.ability[0].gone = m.ability[1].gone = UI_NEVER;
    m.say.words = bt_prompt_for(g_name[0], prompt, (int)sizeof prompt);
    m.say.matchup = m.say.move_type = UI_NO_VALUE;
    m.n_row = 4;
    for (i = 0; i < 4; i++) {
        m.row[i].words = ui_tr(word[i]);
        m.row[i].right = "";
        m.row[i].type = UI_NO_VALUE;
    }
    m.cur = 0;
    m.cur_age = STAND;
    m.press_age = UI_NEVER;
    m.info.name = m.info.about = "";
    m.info.type = m.info.power = m.info.accuracy = m.info.count = UI_NO_VALUE;
    m.gimmick.name = "";
    m.title = m.held = m.refusal = m.mon_ability = m.mon_ability_text = "";
    m.last.words = m.last.right = m.last_label = "";
    m.turn_cur = -1;
    m.hints.n = 0;
    m.hints.right = "";
    ui_page_hint(&m.hints, "A", ui_tr("Select"));
    ui_page_hint(&m.hints, "Arrows", ui_tr("Move"));
    ui_theme_pages()->battle(c, &m);
}

static void bag_item(UiPageItem *q, const UiStyleSample *s, int i, char *name, int cap)
{
    memset(q, 0, sizeof *q);
    q->name = q->text = q->move.name = q->move.text = "";
    q->count = UI_NO_VALUE;
    if (i >= 0 && i < UI_SAMPLE_ITEMS && s->item[i].id != 0) {
        q->id = s->item[i].id;
        q->name = ui_item_full_name((u32)q->id, name, cap);
        q->icon = ui_item_icon((u16)q->id);
        q->count = s->item[i].count;
    }
}

static void draw_bag(EidosUiCtx *c, const UiStyleSample *s)
{
    static UiBagPage m;
    static char pocket[UI_BAG_POCKETS][48], name[UI_BAG_ROWS][64], shown[64], clock[8], right[16];
    int i, at, seen, middle;

    if (g.pass == PREPARE && g.tries == 0) {
        memset(&m, 0, sizeof m);
    }
    seen = m.seen > 0 ? ui_clamp(m.seen, 1, UI_BAG_ROWS - 1) : 7;   /* (what the page said when it was prepared) */
    middle = m.middle;
    page_in(c, &m.in);
    m.step = UI_BAG_LIST;
    m.n_pocket = bag_pockets;
    m.pocket = s->pocket;
    for (i = 0; i < bag_pockets && i < UI_BAG_POCKETS; i++) {
        snprintf(pocket[i], sizeof pocket[i], "%s", bag_pocket_name(i));
        m.pockets[i].name = pocket[i];
    }
    for (m.n = 0; m.n < UI_SAMPLE_ITEMS && s->item[m.n].id != 0; m.n++) {
    }
    m.pockets[s->pocket].n = m.n;
    clock_words(s, clock, (int)sizeof clock);
    m.top.title = ui_tr("BAG");
    m.top.right = pocket[s->pocket];
    m.top.clock = clock;
    m.top.colon = 1;
    at = 1;                             /* (the second item is the chosen one) */
    m.first = middle ? at - seen / 2 : 0;
    m.n_row = seen;
    m.cur = at - m.first;
    m.cur_age = STAND;
    for (i = 0; i < m.n_row; i++) {
        bag_item(&m.row[i].item, s, m.first + i, name[i], (int)sizeof name[i]);
    }
    bag_item(&m.shown, s, at, shown, (int)sizeof shown);
    m.shown.text = ui_item_desc((u32)m.shown.id);
    m.empty = m.said = "";
    m.ask.cur = -1;
    m.ask.longest = "";
    m.ask.press_age = UI_NEVER;
    m.amount = m.amount_max = 1;
    m.price = UI_NO_VALUE;
    m.girl = s->girl;
    m.hints.n = 0;
    ui_page_hint(&m.hints, "A", ui_tr("Choose"));
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    ui_page_hint(&m.hints, "L R", ui_tr("Pocket"));
    ui_page_hint(&m.hints, "Up Down", ui_tr("Move"));
    snprintf(right, sizeof right, "%d/%d", s->pocket + 1, bag_pockets);
    m.hints.right = right;
    ui_theme_pages()->bag(c, &m);
}

static void draw_party(EidosUiCtx *c, const UiStyleSample *s)
{
    static UiPartyPage m;
    static char choose[96], nothing[96], next[96], points[12], right[8], clock[8];
    static PartyMoveWords words[5];
    const UiStyleSampleMon *p = &s->party[0];
    int i, n = 0;

    if (g.pass == PREPARE && g.tries == 0) {
        memset(&m, 0, sizeof m);
    }
    page_in(c, &m.in);
    for (i = 0; i < 6; i++) {
        page_mon(&m.place[i].mon, &s->party[i], g_name[i], (int)sizeof g_name[i]);
        m.place[i].there = s->party[i].species != 0;
        m.place[i].note = UI_NOTE_NONE;
        m.place[i].note_text = "";
        n += m.place[i].there;
    }
    snprintf(right, sizeof right, "%d/6", n);
    clock_words(s, clock, (int)sizeof clock);
    m.top.title = ui_tr("POK\xC3\x89MON");
    m.top.right = right;
    m.top.clock = clock;
    m.top.colon = 1;
    party_words(choose, nothing, next, (int)sizeof choose);
    m.cur = m.detail = 0;
    m.cur_age = STAND;
    m.from = -1;
    m.front = ui_mon_front_form_anim(p->species, 0, p->gender, 0, 0, &m.front_ox, &m.front_oy);
    m.type1 = g.type1;
    m.type2 = g.type2;
    m.held = nothing;
    m.next_label = next;
    m.exp_all = (int)(party_exp_for_level(p->species, 0, p->level + 1u) - party_exp_for_level(p->species, 0, p->level));
    m.exp_now = m.exp_all * 2 / 5;
    snprintf(points, sizeof points, "%d", m.exp_all - m.exp_now);
    m.next = points;
    for (i = 0; i < 4; i++) {
        party_page_move(&m.move[i], p->move[i], p->move[i] != 0 ? party_move_pp(p->move[i]) : 0,
                        p->move[i] != 0 ? party_move_pp(p->move[i]) : 0, &words[i]);
    }
    party_page_move(&m.item.move, 0, 0, 0, &words[4]);
    m.item.name = m.item.text = "";
    m.item.count = UI_NO_VALUE;
    m.prompt = choose;
    m.said.who_x = m.said.who_y = UI_NO_VALUE;
    m.act.longest = "";
    m.act.cur = -1;
    m.act.press_age = UI_NEVER;
    m.confirm.label = m.cancel.label = "";
    m.leave.label = ui_tr("EXIT");
    m.leave.shown = 1;
    m.hints.n = 0;
    ui_page_hint(&m.hints, "A", ui_tr("Choose"));
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    ui_page_hint(&m.hints, m.column == UI_PARTY_ACROSS ? "Left Right" : m.column == UI_PARTY_DOWN ? ui_page_list_arrows() : "Arrows",
                 ui_tr("Move"));
    m.hints.right = "";
    ui_theme_pages()->party(c, &m);
}

/* ---- a page ---- */

/* The world's way to the left behind a page that covers its right side (ui_page_world_right), as in the field. */
static int way_left(const EidosUiCtx *c)
{
    const int h = c->canvas->h;

    return g_ui_world_right[2] > g_ui_world_right[0]
           ? ui_world_left(g_ui_world_right, c->canvas->w, h, 0.0f, 96.0f, 1.0f) : 0;
}

/* The theme in use has a drawing of the page. */
static int page_of_theme(const UiThemePages *t)
{
    if (t == NULL) {
        return 0;
    }
    switch (g.shown) {
    case STYLE_PAGE_TITLE:
        return t->title_menu != NULL;
    case STYLE_PAGE_MENU:
        return t->field_menu != NULL;
    case STYLE_PAGE_BATTLE:
        return t->battle != NULL;
    case STYLE_PAGE_BAG:
        return t->bag != NULL;
    default:
        return t->party != NULL;
    }
}

/* 1 done, 0 not yet, -1 there is none. */
static int page_draw(EidosUiCtx *c)
{
    const UiStyleSample *s = eidos_ui_game_style_sample();

    if (s == NULL) {
        return -1;
    }
    if (!page_of_theme(ui_theme_pages())) {
        return s->page != NULL ? s->page(c, g.shown, s) : -1;
    }
    if (g.shown == STYLE_PAGE_TITLE) {
        return title_menu_card(c);
    }
    switch (g.shown) {
    case STYLE_PAGE_MENU:
        if (field_menu_label == NULL) {
            return -1;
        }
        draw_menu(c, s);
        break;
    case STYLE_PAGE_BATTLE:
        if (bt_prompt_for == NULL) {
            return -1;
        }
        draw_battle(c, s);
        break;
    case STYLE_PAGE_BAG:
        draw_bag(c, s);
        break;
    default:
        draw_party(c, s);
        break;
    }
    return 1;
}

/*
 * The page at work on its canvas, in its style; what a page asks of the whole window is not asked for it.  Preparing it
 * draws nothing: a page keeps its costly parts (fx_part_begin), and one of them is made in a frame until none is
 * missing.  -1 there is none, 0 not yet, 1 done, 2 a part was made or could not be: once more.
 */
static int page_at_work(EidosUiCtx *c)
{
    const int now = title_style_now(), fade = g_ui_fade_left, foot = g_ui_world_foot;
    const unsigned long long from = bw_clock_ns();
    static const char *const name[STYLE_PAGES] = { "title menu", "X menu", "battle", "Bag", "Pokemon list" };
    int right[4], done, more = 0, w, h;
    EidosUiCtx own = *c;
    FxSpare spare;

    memcpy(right, g_ui_world_right, sizeof right);
    g_ui_world_right[2] = -1;
    ui_theme_select(k_id[g.style]);
    style_cards_page(c->canvas->w, c->canvas->h, &w, &h);
    ui_theme_pages_canvas(w, h);
    ui_begin_fine(&own, &g_canvas, w, h, c->canvas->k, 2);
    own.safe_l = own.safe_t = own.safe_r = own.safe_b = 0;
    ACC_HOOK(acc_drawn_quiet, 1);
    fx_guest(1);
    if (own.clip.w <= 0) {
        done = -1;
    } else if (g.pass == DRAW) {
        done = page_draw(&own);
    } else if (fx_spare_begin(&own, &spare)) {
        done = page_draw(&own);
        more = fx_spare_end(&own, &spare);
    } else {
        done = 1;                       /* (the chooser itself made a part in this frame) */
        more = 1;
    }
    fx_guest(0);
    ACC_HOOK(acc_drawn_quiet, 0);
    if (g.shown == STYLE_PAGE_TITLE && done > 0) {
        g.place[g.style][0] = g.place[g.style][1] = 0.0f;
        if (eidos_title_scene_menu != NULL) {
            eidos_title_scene_menu(&g.place[g.style][0], &g.place[g.style][1]);
        }
    }
    g.left = g.shown == STYLE_PAGE_MENU ? way_left(&own) : 0;
    ui_theme_pages_canvas(0, 0);
    ui_theme_select(k_id[now]);
    if (ui_theme_active()->frame_begin != NULL) {
        ui_theme_active()->frame_begin();
    }
    memcpy(g_ui_world_right, right, sizeof right);
    g_ui_world_foot = foot;
    g_ui_fade_left = fade;
    say(name[g.shown], g.style, from);
    return done > 0 && more ? 2 : done;
}

/* The page stands over the blurred field in that style. */
static int page_blurred(int page, int style)
{
    const UiStyleSample *s = eidos_ui_game_style_sample();

    return (page == STYLE_PAGE_BAG || page == STYLE_PAGE_PARTY) && s->blurred != NULL && s->blurred(style, page);
}

/* It needs the place's pictures. */
static int page_wants_place(int page, int style)
{
    return page == STYLE_PAGE_MENU || page == STYLE_PAGE_BATTLE || page_blurred(page, style);
}

/* The canvas brought down to the card, each pixel the mean of those it stands for, over the place's picture: some rows
 * a frame.  1 done, 0 not yet, -1 no memory. */
static int bring_down(Shown *to)
{
    const int sw = g_canvas.w * g_canvas.sub, sh = g_canvas.h * g_canvas.sub, w = g.w, h = g.h;
    const WorldCard *k = g.shown != STYLE_PAGE_TITLE && g.ground_state == 2 ? &g.ground->card : NULL;
    const u8 *ground = k == NULL ? NULL : g.shown == STYLE_PAGE_BATTLE ? k->battle
                       : page_blurred(g.shown, g.style) ? k->blurred : k->field;
    const int gw = k == NULL ? 0 : g.shown == STYLE_PAGE_BATTLE ? w : w + 2 * k->side;
    const int gx = k == NULL || g.shown == STYLE_PAGE_BATTLE ? 0
                   : ui_clamp(k->side + (int)((float)g.left * (float)w / (float)g_canvas.w + 0.5f), 0, 2 * k->side);
    const int rows = ui_clamp((int)((long long)DOWN_PIXELS * h / ((long long)sw * sh)), 1, h);
    u8 *out;
    int x, y, xx, yy, stop;

    if (g.down == NULL) {
        g.down = (u8 *)malloc((size_t)w * (size_t)h * 4u);
        g.down_y = 0;
    }
    if (g.down == NULL) {
        return -1;
    }
    out = g.down + (size_t)g.down_y * (size_t)w * 4u;
    stop = g.down_y + rows < h ? g.down_y + rows : h;
    for (y = g.down_y; y < stop; y++) {
        const int y0 = y * sh / h, y1 = (y + 1) * sh / h > y0 ? (y + 1) * sh / h : y0 + 1;

        for (x = 0; x < w; x++, out += 4) {
            const int x0 = x * sw / w, x1 = (x + 1) * sw / w > x0 ? (x + 1) * sw / w : x0 + 1;
            const u32 n = (u32)((x1 - x0) * (y1 - y0));
            u32 r = 0, gr = 0, b = 0, a = 0;

            for (yy = y0; yy < y1; yy++) {
                const u8 *sp = g_canvas.rgba + ((size_t)yy * (size_t)sw + (size_t)x0) * 4u;

                for (xx = x0; xx < x1; xx++, sp += 4) {
                    r += sp[0] * (u32)sp[3];
                    gr += sp[1] * (u32)sp[3];
                    b += sp[2] * (u32)sp[3];
                    a += sp[3];
                }
            }
            if (g.shown == STYLE_PAGE_TITLE) {
                out[0] = (u8)(a > 0u ? r / a : 0u);
                out[1] = (u8)(a > 0u ? gr / a : 0u);
                out[2] = (u8)(a > 0u ? b / a : 0u);
                out[3] = (u8)(a / n);
            } else {
                static const u8 none[3] = { 0, 0, 0 };
                const u8 *q = ground != NULL ? ground + ((size_t)y * (size_t)gw + (size_t)(gx + x)) * 4u : none;
                const u32 all = 255u * n, clear = all - a;

                out[0] = (u8)((r + q[0] * clear) / all);
                out[1] = (u8)((gr + q[1] * clear) / all);
                out[2] = (u8)((b + q[2] * clear) / all);
                out[3] = 255;
            }
        }
    }
    g.down_y = stop;
    if (stop < h) {
        return 0;
    }
    free(to->px);
    to->px = g.down;
    g.down = NULL;
    return 1;
}

/* ---- the carousel ---- */

static void pictures_forget(void)
{
    int i, j;

    for (i = 0; i < STYLE_PAGES; i++) {
        for (j = 0; j < STYLES; j++) {
            free(g.pic[i][j].px);
        }
    }
    memset(g.pic, 0, sizeof g.pic);
    for (j = 0; j < STYLES; j++) {
        free(g.face[j].px);
    }
    memset(g.face, 0, sizeof g.face);
    free(g.down);
    g.down = NULL;
    free(g_canvas.rgba);
    memset(&g_canvas, 0, sizeof g_canvas);
    fx_guest_forget();
    if (title_backdrop_small_drop != NULL) {
        title_backdrop_small_drop();
    }
    g.pass = REST;
    g.in = 0;
    g.at = 0;
    g.next = -1;
    g.frames = 0;
    ground_drop();
}

void style_cards_close(void)
{
    if (g.open) {
        pictures_forget();
        g.open = 0;
        say("closed", -1, bw_clock_ns());
    }
}

void style_cards_open(void)
{
    style_cards_close();
    memset(&g, 0, sizeof g);
    g.next = -1;
    g.open = style_cards_there();
    g.from = bw_clock_ns();
}

/* 1: every style has the page, 0: not yet, -1: one of them never will, so no card shows it. */
static int page_there(int shown)
{
    int i, all = 1;

    for (i = 0; i < STYLES; i++) {
        if (g.pic[shown][i].none) {
            return -1;
        }
        all = all && g.pic[shown][i].px != NULL;
    }
    return all;
}

static int all_there(void)
{
    int i;

    for (i = 0; i < STYLE_PAGES && page_there(i) != 0; i++) {
    }
    return i == STYLE_PAGES;
}

/* The next one that is there. */
static int page_after(int shown)
{
    int i;

    for (i = 1; i < STYLE_PAGES && page_there((shown + i) % STYLE_PAGES) <= 0; i++) {
    }
    return (shown + i) % STYLE_PAGES;
}

/* The next page to draw into g.shown and g.style: 0, there is none now. */
static int page_pick(void)
{
    const UiStyleSample *s = eidos_ui_game_style_sample();
    int i, j;

    for (i = 0; i < STYLE_PAGES; i++) {
        if (i == STYLE_PAGE_MENU) {
            /* the title menus stand: what the others need, a frame each */
            if (!load_ahead(s)) {
                return 0;
            }
            if (g.ground_state == 0) {
                ground_ask(s);
            } else if (g.ground_state == 1) {
                ground_look();
            }
        }
        for (j = 0; j < STYLES && page_there(i) == 0; j++) {
            if (g.pic[i][j].px == NULL) {
                if (page_wants_place(i, j) && g.ground_state < 2) {
                    continue;           /* (it is not made yet: the pages that need none go first) */
                }
                g.shown = i;
                g.style = j;
                if (page_wants_place(i, j) && g.ground_state == 3) {
                    g.pic[i][j].none = 1;       /* (nothing to stand on) */
                    break;
                }
                return 1;
            }
        }
    }
    return 0;
}

static void go_on(void)
{
    if (g.next >= 0) {
        if (++g.frames >= FADE) {
            g.at = g.next;
            g.next = -1;
            g.frames = 0;
        }
    } else if (page_there(g.at) > 0 && ++g.frames >= HOLD) {
        const int to = page_after(g.at);

        if (to != g.at) {
            g.next = to;
            g.frames = 0;
        }
    }
}

void style_cards_step(EidosUiCtx *c, int w, int h)
{
    if (!g.open || w < 8 || h < 8) {
        return;
    }
    if (g.w != w || g.h != h) {
        pictures_forget();              /* (the window's size changed) */
        g.w = w;
        g.h = h;
    }
    if (g.wait < OPENING) {
        g.wait++;
        return;
    }
    if (page_there(STYLE_PAGE_TITLE) > 0 && g.in < FADE) {
        g.in++;
    }
    go_on();
    if (g.pass == DOWN) {
        const unsigned long long from = bw_clock_ns();
        const int done = bring_down(&g.pic[g.shown][g.style]);

        if (done < 0) {
            g.pic[g.shown][g.style].none = 1;
        }
        if (done != 0) {
            fx_guest_forget();
            g.pass = REST;
        }
        say(done != 0 ? "brought down" : "brought down in part", g.style, from);
        return;
    }
    if (g.pass == REST && all_there()) {
        if (g_canvas.rgba != NULL) {    /* (what they were made with goes) */
            free(g_canvas.rgba);
            memset(&g_canvas, 0, sizeof g_canvas);
            ground_drop();
            say("all of them are there", -1, bw_clock_ns());
        }
        return;
    }
    if (g.pass != REST || page_pick()) {
        int done;

        if (g.pass == REST) {
            g.pass = PREPARE;
            g.tries = 0;
        }
        done = page_at_work(c);
        if (done < 0) {
            g.pic[g.shown][g.style].none = 1;
            g.pass = REST;
        } else if (done == 0) {
            g.pass = REST;              /* (the menu is not read yet) */
        } else if (g.pass == DRAW) {
            g.pass = DOWN;
        } else if (++g.tries >= (done == 2 ? PATIENCE : 2)) {
            g.pass = DRAW;              /* (twice at least: a list says how many rows it shows, and where) */
        }
    }
}

/* Sixteen opaque pixels: `s` and `t` of 256 of the two pictures.  (A fixed count, for the compiler's wide registers.) */
#if defined(__i386__)
__attribute__((target("sse2")))
#endif
static void mix_16(u8 *restrict out, const u8 *restrict a, const u8 *restrict b, u16 s, u16 t)
{
    int i;

    for (i = 0; i < 64; i++) {
        out[i] = (u8)((u16)((u16)(a[i] * s) + (u16)(b[i] * t)) >> 8);
    }
    for (i = 3; i < 64; i += 4) {
        out[i] = 255;
    }
}

static u32 mix_1(u32 a, u32 b, u32 s, u32 t, u32 shade)
{
    const u32 wa = (a >> 24) * s, wb = (b >> 24) * t, all = wa + wb, clear = 255u - shade;
    const u32 al = shade + (all >> 8) * clear / 255u;
    u32 out = al << 24;
    int i;

    for (i = 0; i < 24 && all != 0u; i += 8) {
        const u32 v = (((a >> i) & 255u) * wa + ((b >> i) & 255u) * wb) / all;

        out |= v * (all >> 8) * clear / (al * 255u) << i;
    }
    return out;
}

/* `t` of 256 of the way from one picture (NULL: a card with nothing on it yet) to the other, what is clear included, and
 * `shade` of 255 of black over it. */
static void mix_into(u32 *out, const u32 *from, const u32 *to, int n, u32 t, u32 shade)
{
    const u32 s = 256u - t, keep = 256u - (shade * 256u + 127u) / 255u;
    /* where one of the two is clear and the other is not, by far the most of what is not opaque: its colour is the
     * other's, `dim` of 256 of it left under the black */
    const u32 al[2] = { shade + (255u * s >> 8) * (255u - shade) / 255u, shade + (255u * t >> 8) * (255u - shade) / 255u };
    const u32 dim[2] = { al[0] > 0u ? (255u * s >> 8) * (255u - shade) * 256u / (al[0] * 255u) : 0u,
                         al[1] > 0u ? (255u * t >> 8) * (255u - shade) * 256u / (al[1] * 255u) : 0u };
    u32 empty[16];
    int i, j;

    for (j = 0; j < 16; j++) {
        empty[j] = 0xFF1A1410u;
    }
    for (i = 0; i < n; i += 16) {
        const u32 *a = from != NULL ? from + i : empty, *b = to + i;
        const int m = ui_min(16, n - i);
        u32 full = m == 16 ? 0xFFFFFFFFu : 0u;

        for (j = 0; j < m; j++) {
            full &= a[j] & b[j];
        }
        if (full >= 0xFF000000u) {
            mix_16((u8 *)(out + i), (const u8 *)a, (const u8 *)b, (u16)(s * keep >> 8), (u16)(t * keep >> 8));
        } else {
            for (j = 0; j < m; j++) {
                const int of_b = a[j] < 0x01000000u;
                const u32 v = of_b ? b[j] : a[j];

                if (v >= 0xFF000000u && (of_b || b[j] < 0x01000000u)) {
                    out[i + j] = al[of_b] << 24 | (((v & 0xFF00FFu) * dim[of_b] >> 8) & 0xFF00FFu)
                                 | (((v & 0xFF00u) * dim[of_b] >> 8) & 0xFF00u);
                } else {
                    out[i + j] = mix_1(a[j], b[j], s, t, shade);
                }
            }
        }
    }
}

int style_cards_draw(EidosUiCtx *c, int style, int x, int y, int shade)
{
    const u8 *p = g.pic[g.at][style].px, *to = g.next >= 0 && g.frames > 0 ? g.pic[g.next][style].px : NULL;
    Face *f = &g.face[style];
    UiImage im = { g.w, g.h, p };

    if (!g.open || p == NULL || g.in == 0) {
        return 0;
    }
    if (g.in < FADE || to != NULL || shade > 0) {
        const int t = g.in < FADE ? 256 * g.in / FADE : to != NULL ? 256 * g.frames / FADE : 0;

        if (f->px == NULL) {
            f->px = (u32 *)malloc((size_t)g.w * (size_t)g.h * 4u);
            f->from = NULL;
        }
        if (f->px != NULL && (f->from != p || f->to != to || f->t != t || f->in != g.in || f->shade != shade)) {
            const int opening = g.in < FADE;        /* (the three come up together) */

            mix_into(f->px, opening ? NULL : (const u32 *)(const void *)p, (const u32 *)(const void *)(opening || to == NULL ? p : to),
                     g.w * g.h, (u32)t, (u32)shade);
            f->from = p;
            f->to = to;
            f->t = t;
            f->in = g.in;
            f->shade = shade;
        }
        im.rgba = f->px != NULL ? (const u8 *)f->px : p;
    }
    if ((g.at == STYLE_PAGE_TITLE || (g.next == STYLE_PAGE_TITLE && to != NULL)) && title_backdrop_small != NULL) {
        title_backdrop_small(c, x, y, g.w, g.h);    /* (nothing where a scene stands behind the menu) */
    }
    fx_image(c, (float)x, (float)y, &im, 1, 255, 0, 0);
    return 1;
}

void style_cards_dots(EidosUiCtx *c, int x, int y, int w)
{
    const int now = g.next >= 0 && g.frames * 2 >= FADE ? g.next : g.at;
    int i, n = 0, at = 0;

    for (i = 0; i < STYLE_PAGES; i++) {
        if (page_there(i) >= 0) {
            at = i == now ? n : at;
            n++;
        }
    }
    x += (w - (n * 8 - 4)) / 2;
    for (i = 0; g.open && n > 1 && i < n; i++) {
        ui_fill(c, x + i * 8, y, 4, 4, UI_RAW(i == at ? 0xFFFFFFu : 0x5A6070u), 255);
    }
}

/* The scene's `f` (0 to 1 of the window) stands `d` further on the menu's page: how much of the window a card may show, so
 * that it has it there too and asks for nothing past the window's edges. */
static float part_for(float f, float d)
{
    return d > 0.0f ? f / (f + d) : (1.0f - f) / (1.0f - f - d);
}

/* Where that part begins. */
static int part_from(float f, float d, float part, int size)
{
    return (int)((float)size * fminf(fmaxf(f - (f + d) * part, 0.0f), 1.0f - part));
}

void style_cards_scene(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int style, int x, int y, int w, int h)
{
    const float dot = (float)in->win_h / 360.0f;
    const int k = c->canvas->k, i = view->n_inset;
    const UiStyleSample *s = eidos_ui_game_style_sample();
    float nx = 0.0f, ny = 0.0f, dx, dy, part;

    if (!g.open || (g.at != STYLE_PAGE_TITLE && g.next != STYLE_PAGE_TITLE) || g.pic[STYLE_PAGE_TITLE][style].px == NULL
        || eidos_title_scene_now == NULL || !title_scene_behind() || i >= EIDOS_VIEW_INSETS) {
        return;
    }
    eidos_title_scene_now(&nx, &ny);
    dx = (g.place[style][0] - nx) * dot / (float)in->win_w;
    dy = (g.place[style][1] - ny) * dot / (float)in->win_h;
    part = fmaxf(fminf(part_for(s->head_x, dx), part_for(s->head_y, dy)), 0.6f);
    view->inset[i].x = x * k;
    view->inset[i].y = y * k;
    view->inset[i].w = w * k;
    view->inset[i].h = h * k;
    view->inset[i].src_x = part_from(s->head_x, dx, part, in->win_w);
    view->inset[i].src_y = part_from(s->head_y, dy, part, in->win_h);
    view->inset[i].src_w = (int)((float)in->win_w * part);
    view->inset[i].src_h = (int)((float)in->win_h * part);
    if (style_cards_upright(in->win_w, in->win_h)) {        /* (the card is wide: the window's whole width, about the same place) */
        const int high = in->win_w * 9 / 16;

        view->inset[i].src_x = 0;
        view->inset[i].src_y = ui_clamp((int)((float)in->win_h * s->head_y) - high * 2 / 5, 0, in->win_h - high);
        view->inset[i].src_w = in->win_w;
        view->inset[i].src_h = high;
    }
    view->n_inset++;
}
