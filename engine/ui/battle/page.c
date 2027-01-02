/*
 * engine/ui/battle/page.c -- the battle for a theme that draws it whole
 * (theme_battle.h): what every screen of a battle fills in, how long each
 * thing has been there, and the spots the theme gave back.
 *
 * Each screen's own part (its list, its keys) is in the screen's file, beside
 * the plain arrangement's.  The pointer is tested against the spots of the
 * frame before: that is the picture the player saw.
 */

#include "battle.h"
#include "../key_move.h"

static UiBattle g_page, g_was;
static char g_words[8192];
static int g_words_n;
static struct {
    u32 frame;                  /* the last frame a page was filled */
    int state, before, cur, from, pressed;
    u32 state_at, cur_at, press_at, moves_at, level_at;
} g_at;

/* A copy of a text that lives until the next frame. */
const char *bt_page_keep(const char *s)
{
    const size_t n = strlen(s) + 1u;
    char *at = g_words + g_words_n;

    if ((size_t)g_words_n + n > sizeof g_words) {
        return "";
    }
    memcpy(at, s, n);
    g_words_n += (int)n;
    return at;
}

/* The frame before's page when it was the same screen: its spots are this one's. */
const UiBattle *bt_page_was(void)
{
    return &g_was;
}

/* The box of a spot, for the arrows (key_move.h). */
EidosUiRect bt_page_box(const UiSpot *s)
{
    return ui_spot_box(s);
}

/* The arrow pressed this frame (taken from the game) over the entries at
 * `at`: the nearest one mostly that way, else the farthest the other way;
 * -1: it does not move.  A leaning list has nothing to its left and right. */
int bt_page_step(const EidosUiRect *at, const int *enabled, int n, int cur)
{
    const u32 k = eidos_ui_keys_pressed();
    int dx, dy, i, pass;

    eidos_ui_take_keys(UI_KEY_ARROWS);
    if (!ui_key_arrow(k, &dx, &dy) || n <= 0) {
        return -1;
    }
    if (cur < 0 || cur >= n || at[cur].w <= 0) {
        for (i = 0; i < n; i++) {
            if (enabled[i] && at[i].w > 0) {
                return i;
            }
        }
        return -1;
    }
    for (pass = 0; pass < 2; pass++) {
        int best = -1, best_cost = 0;

        for (i = 0; i < n; i++) {
            const int ex = (at[i].x + at[i].w / 2) - (at[cur].x + at[cur].w / 2);
            const int ey = (at[i].y + at[i].h / 2) - (at[cur].y + at[cur].h / 2);
            const int along = (ex * dx + ey * dy) * (pass == 0 ? 1 : -1), across = abs(ex * dy + ey * dx);
            const int cost = pass == 0 ? along + 2 * across : 2 * across - along;

            if (i == cur || !enabled[i] || at[i].w <= 0 || along <= 0 || across > 2 * along) {
                continue;
            }
            if (best < 0 || cost < best_cost) {
                best = i;
                best_cost = cost;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

/* ---- the Pokemon ---- */

static int mon_place(const Bt *b, int vp)
{
    const int k = vp / 2 - 1;           /* the game's place on its side; the other side counts from its own left */

    if (b->rule == 0) {
        return 0;
    }
    return (vp & 1) == 0 ? k : (b->rule == 1 ? 1 : 2) - k;
}

static void fill_mon(EidosUiCtx *c, const Bt *b, int vp, u8 *poke, int gs, const GaugeView *gv, UiBattleMon *m)
{
    MonView v;

    memset(m, 0, sizeof *m);
    bt_mon_view(gs > 0 ? bt_gauge_poke(b, vp, poke) : poke, &v);
    m->name = bt_page_keep(v.name);
    m->species = v.species;
    m->form = v.form;
    m->gender = gs > 0 ? gv->gender : v.gender;
    m->level = gs > 0 ? gv->level : v.level;
    m->hp = gs > 0 ? gv->hp : v.hp;
    m->maxhp = gs > 0 ? gv->maxhp : v.maxhp;
    m->status = gauge_badge(b, vp);
    m->place = mon_place(b, vp);
    m->icon = ui_mon_icon((u16)m->species, (u8)m->form, m->gender, 0);
    m->icon2 = ui_mon_icon((u16)m->species, (u8)m->form, m->gender, 1);
    if (!bt_mon_rect(c, vp, &m->at)) {
        memset(&m->at, 0, sizeof m->at);
    }
}

extern int ov094_BTLV_EFFECT_GetCompetitorType(void) __attribute__((weak));

static void fill_foes(EidosUiCtx *c, const Bt *b, UiBattle *m)
{
    int vp, i;

    for (vp = 3; vp <= 7; vp += 2) {
        u8 *poke = bt_poke_at_view(b, vp);
        GaugeView gv;
        const int gs = poke != NULL ? bt_plate_read(b, vp, &gv) : 0;

        if (gs <= 0) {
            continue;
        }
        /* from the left; a rotation's front one first */
        i = m->n_foe++;
        while (b->rule != 3 && i > 0 && m->foe[i - 1].place > mon_place(b, vp)) {
            m->foe[i] = m->foe[i - 1];
            i--;
        }
        fill_mon(c, b, vp, poke, gs, &gv, &m->foe[i]);
        m->foe[i].turn = vp / 2 - 1;
        /* a wild Pokemon whose species is caught: the DS's gauge marks it */
        m->foe[i].caught = gv.caught && ov094_BTLV_EFFECT_GetCompetitorType != NULL
                           && ov094_BTLV_EFFECT_GetCompetitorType() == 0;
    }
}

static void fill_mine(EidosUiCtx *c, const Bt *b, UiBattle *m)
{
    u8 *chooser = rdp(b->core, 0xBC);
    int vp, i;

    for (vp = 2; vp <= 6; vp += 2) {
        u8 *poke = bt_poke_at_view(b, vp);
        UiBattleMon *w = &m->mine[m->n_mine];
        GaugeView gv;
        int gs;

        if (poke == NULL) {
            continue;
        }
        gs = bt_plate_read(b, vp, &gv);
        if (gs <= 0) {
            MonView v;

            /* the one that chooses: its gauge slides in a moment after the menu */
            bt_mon_view(poke, &v);
            if (poke != chooser || v.hp <= 0) {
                continue;
            }
        }
        fill_mon(c, b, vp, poke, gs, &gv, w);
        if (gs > 0) {
            w->exp = gv.exp;
            w->expmax = gv.expmax > 0 ? gv.expmax : 0;
        } else {
            bt_own_exp(poke, &w->exp, &w->expmax);
        }
        w->chooses = poke == chooser && (b->screen == 1 || b->screen == 2 || b->screen == 3 || b->screen == 5);
        w->turn = b->rule == 3 ? vp / 2 - 1 : 0;
        m->n_mine++;
    }
    if (b->rule == 3) {
        /* the order they stand in, the turn shown included */
        for (i = 0; i < m->n_mine; i++) {
            m->mine[i].turn = bt_rot_turn_of(m->mine[i].place * 2 + 2);
        }
        for (i = 1; i < m->n_mine; i++) {
            int k;

            for (k = i; k > 0 && m->mine[k - 1].turn > m->mine[k].turn; k--) {
                const UiBattleMon t = m->mine[k];

                m->mine[k] = m->mine[k - 1];
                m->mine[k - 1] = t;
            }
        }
    }
}

/* ---- the page ---- */

/* A page with nothing of a battle in it yet. */
static UiBattle *page_empty(EidosUiCtx *c, const EidosUiFrame *in, int form, int state)
{
    UiBattle *m = &g_page;
    const int gap = in->frame - g_at.frame > 2u;

    if (gap || g_page.state != state) {
        memset(&g_was, 0, sizeof g_was);
    } else {
        g_was = g_page;
    }
    if (gap || g_at.state != state) {
        g_at.before = gap ? UI_BTL_SAY : g_at.state;
        g_at.state = state;
        g_at.state_at = in->frame;
        g_at.cur = -2;
        g_at.pressed = 0;
        g_at.from = -2;
    }
    if (gap) {
        g_at.level_at = in->frame;
    }
    g_at.frame = in->frame;
    memset(m, 0, sizeof *m);
    g_words_n = 0;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_at.state_at;
    m->in.closing = UI_NEVER;
    m->state = state;
    m->state_before = g_at.before;
    m->form = form;
    m->say.words = "";
    m->say.matchup = m->say.move_type = UI_NO_VALUE;
    m->info.name = m->info.about = "";
    m->info.type = m->info.power = m->info.accuracy = m->info.count = UI_NO_VALUE;
    m->gimmick.name = "";
    m->title = m->held = m->refusal = m->mon_ability = m->mon_ability_text = "";
    m->turn_cur = -1;
    m->hints.right = "";
    m->cur = -1;
    m->press_age = UI_NEVER;
    m->last.words = m->last.right = m->last_label = "";
    m->ability[0].gone = m->ability[1].gone = UI_NEVER;
    return m;
}

/* The preview's (--preview-serve, sdk/preview.h): no battle stands behind it. */
UiBattle *bt_page_preview(EidosUiCtx *c, const EidosUiFrame *in, const BwPreviewPlate mon[2][2], int plates,
                          const char *words)
{
    const int doubles = mon[0][1].there || mon[1][1].there;
    UiBattle *m = page_empty(c, in, doubles ? UI_BTL_DOUBLE : UI_BTL_SINGLE, UI_BTL_SAY);
    int k;

    for (k = 0; plates && k < 4; k++) {
        const int side = k >> 1, place = side ? 1 - (k & 1) : k & 1;    /* (the foes stand the other way round) */
        const BwPreviewPlate *p = &mon[side][place];
        UiBattleMon *w = side ? &m->foe[m->n_foe] : &m->mine[m->n_mine];
        char name[40];

        if (!p->there) {
            continue;
        }
        species_name(p->species, name, (int)sizeof name);
        w->name = bt_page_keep(name);
        w->species = p->species;
        w->form = p->form;
        w->gender = p->gender;
        w->level = p->level;
        w->hp = p->hp;
        w->maxhp = p->maxhp;
        w->status = UI_NO_VALUE;
        w->place = doubles ? k & 1 : 0;
        w->icon = ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 0);
        w->icon2 = ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 1);
        w->expmax = side ? 0 : 1;
        if (side) {
            m->n_foe++;
        } else {
            m->n_mine++;
        }
    }
    m->say.words = bt_page_keep(words);
    return m;
}

UiBattle *bt_page_begin(EidosUiCtx *c, const EidosUiFrame *in, const Bt *b, int state)
{
    UiBattle *m = page_empty(c, in, b->rule >= 0 && b->rule <= 3 ? b->rule : 0, state);
    int side;

    fill_foes(c, b, m);
    fill_mine(c, b, m);
    for (side = 0; side < 2; side++) {
        /* the state of the balls lasts; they show only while the game shows its bar */
        m->balls_up[side] = bt_balls_now(b, side, m->balls[side], &m->balls_age[side]) && bt_balls_shown(side);
    }
    bt_page_say(b, &m->say);
    bt_page_ability(b, m);
    return m;
}

/* The list's cursor, and that its entry was taken (`pressed`). */
void bt_page_cursor(UiBattle *m, int cur, int pressed)
{
    m->cur = cur;
    if (cur != g_at.cur) {
        g_at.cur_at = g_at.cur == -2 ? m->in.frame - 600u : m->in.frame;     /* (the first one did not move there) */
        g_at.cur = cur;
    }
    if (pressed && !g_at.pressed) {
        g_at.press_at = m->in.frame;
    }
    g_at.pressed = pressed;
    m->cur_age = m->in.frame - g_at.cur_at;
    m->press_age = pressed ? m->in.frame - g_at.press_at : UI_NEVER;
}

/* Whose moves show (a rotation battle's buttons change it). */
void bt_page_moves_of(UiBattle *m, int who)
{
    if (who != g_at.from) {
        g_at.moves_at = g_at.from == -2 ? m->in.frame - 600u : m->in.frame;
        g_at.from = who;
    }
    m->moves_from = who;
    m->moves_age = m->in.frame - g_at.moves_at;
}

/* The level-up's figures came or changed. */
void bt_page_level(UiBattle *m, const Bt *b)
{
    static int last;
    const u8 *poke;
    int vp, i;

    m->level.up = bt_page_level_read(b, &m->level, &poke);
    if (m->level.up != last) {
        last = m->level.up;
        g_at.level_at = m->in.frame;
    }
    m->level.age = m->in.frame - g_at.level_at;
    for (vp = 2; m->level.up && vp <= 6; vp += 2) {
        for (i = 0; bt_poke_at_view(b, vp) == poke && i < m->n_mine; i++) {
            if (m->mine[i].place == mon_place(b, vp)) {
                m->mine[i].levelled = m->level.here = 1;
            }
        }
    }
}

void bt_page_hint(UiBattle *m, const char *key, const char *what)
{
    UiPageHints *h = &m->hints;

    if (h->n < UI_PAGE_HINTS) {
        h->hint[h->n].key = key;
        h->hint[h->n].what = ui_tr(what);
        h->n++;
    }
}

/* Draws it, and does what the key hints are tapped for.  A theme that has
 * the battle has all of the pages this file fills. */
void bt_page_draw(EidosUiCtx *c, EidosUiView *view, UiBattle *m, void (*page)(EidosUiCtx *c, UiBattle *m))
{
    bt_weather(c, c->canvas->w, c->canvas->h);
    page(c, m);
    ui_page_own_motion();
    view->bottom = m->foot_h * ui_canvas_sub(c->canvas);
    bt_right_free(m->free_y);
    (void)ui_page_hints_input(&m->hints);
}
