/*
 * engine/ui/battle/shell.c -- what every screen of a battle draws: the plates, the
 * message and their places.
 */

#include "battle.h"
#include "../title/style_plain.h"

/* The canvas row under the foes' plates when they stand at the right of
 * the screen (Harmonia), 0 when they stand at the left. */
static int g_foe_right_bottom;

/* Non-zero while a battle runs (its view's work is up): its upper screen is
 * the battle, whatever colour the 3D's place holds in the screen's picture
 * (engine/ui/field/'s lower-only takes a dark upper screen for a blanked one). */
int eidos_ui_battle_running(void)
{
    Bt b;

    return bt_read(&b);
}

int eidos_ui_battle_right_free_y(void)
{
    return g_foe_right_bottom;
}

/* A theme's page says it itself. */
void bt_right_free(int y)
{
    g_foe_right_bottom = y;
}

/* The plates, the balls and the weather as they are, for a page that a theme draws over them (UiThemePages.battle_lists). */
void bt_plates_under(EidosUiCtx *c, const Bt *b)
{
    UiBattleLayout l;
    Shell s;

    bt_shell_layout(c, b, &s);
    bt_battle_begin(c, &s, &l, UI_BATTLE_MESSAGE);
    bt_shell_draw(c, b, &s, NULL, 0);
}

/* The own plates' column, and the row over n of them. */
static void shell_column(const EidosUiCtx *c, Shell *s)
{
    s->pw = ui_clamp(c->canvas->w * 35 / 100, 150, 166);
    s->px = c->canvas->w - s->pw - 6;
}

static int shell_top(const EidosUiCtx *c, int n)
{
    return c->canvas->h - ui_bar_h(c) - 6 - n * (PLATE_H + PLATE_GAP) + PLATE_GAP - 4;
}

void bt_shell_layout(EidosUiCtx *c, const Bt *b, Shell *s)
{
    int h = c->canvas->h;
    int vp, i, n = 0, room;
    u8 *chooser = rdp(b->core, 0xBC);

    shell_column(c, s);
    for (vp = 2; vp <= 6; vp += 2) {
        u8 *poke = bt_poke_at_view(b, vp);
        MonView m;

        if (poke == NULL) {
            continue;
        }
        /* a shown gauge; or the Pokemon choosing a command, whose gauge the
         * game slides in a few frames after the menu: its plate is there
         * from the start, so the sheets above it do not jump */
        if (bt_plate_read(b, vp, &(GaugeView){ 0 }) != 0) {
            s->own_vp[n++] = vp;
        } else if (poke == chooser) {
            bt_mon_view(poke, &m);
            if (m.hp > 0) {
                s->own_vp[n++] = vp;
            }
        }
    }
    /* The plates stay in the field's order, whoever chooses (the chooser
     * has its corners in the scene).  Before, the chooser's plate moved
     * to the bottom, so the two plates traded places every turn and an
     * attack on one Pokemon could seem to take the other's HP (#24). */
    (void)i;
    n = bt_rot_order(b, s, n);
    room = (h - ui_bar_h(c) - 6 - 120) / (PLATE_H + PLATE_GAP);
    if (room < 1) {
        room = 1;
    }
    if (n > room && !g_bt_rot) {
        memmove(s->own_vp, s->own_vp + (n - room), (size_t)room * sizeof(int));
        n = room;
    }
    s->n = n;
    s->top = shell_top(c, n);
    if (g_bt_rot) {
        int tot = 0;

        for (i = 0; i < n; i++) {
            tot += (g_bt_rot_role[i] != 0 ? 24 : PLATE_H) + (i > 0 ? PLATE_GAP : 0);
        }
        if (rot_style() == UI_ROT_ICONS && n == 0) {
            tot = PLATE_H;      /* the front Pokemon fainted: its place stays, the icons beside it */
        }
        s->top = h - ui_bar_h(c) - 6 - tot - 4;
    }
    s->what = UI_BATTLE_MESSAGE;
    s->move_w = 0;
}

/*
 * The places of the screen's parts (theme.h's UiBattleLayout): Kosmos's
 * (the plates bottom right with the 2x2 sheets above them, the foes' plates
 * top left, the message bottom left), then the theme's changes.  `what`:
 * UI_BATTLE_MESSAGE, _COMMANDS or _MOVES.
 */
void bt_battle_place(EidosUiCtx *c, const Shell *s, UiBattleLayout *l, int what)
{
    int w = c->canvas->w, h = c->canvas->h, i, th = 26, g = 3, tw = (s->pw - g) / 2;
    int x0 = s->px, y0 = s->top - 2 * th - g;
    const UiThemeOps *t = ui_theme_active();

    memset(l, 0, sizeof(*l));
    l->w = w;
    l->h = h;
    l->bar = ui_bar_h(c);
    l->n_own = s->n;
    for (i = 0; i < s->n && i < 3; i++) {
        l->own[i].x = s->px;
        l->own[i].y = s->top + 4 + i * (PLATE_H + PLATE_GAP);
        l->own[i].w = s->pw;
        l->own[i].h = PLATE_H;
    }
    l->foe_x = 6;
    l->foe_y = 6;
    l->foe_w = ui_clamp(w * 34 / 100, 120, 170);
    l->foe_step = 27;
    l->foe_balls_x = 6;
    l->foe_balls_y = -1;            /* under the last foe plate */
    l->own_balls_x = s->px + s->pw;
    l->own_balls_y = s->top - 22;
    l->own_balls_right = 1;
    l->msg.x = 6;
    l->msg.y = h - ui_bar_h(c) - 6 - 40;
    l->msg.w = s->px - 6 - 6;
    l->msg.h = 40;
    for (i = 0; i < 4; i++) {
        l->cmd[i].x = l->move[i].x = x0 + (i % 2) * (tw + g);
        l->cmd[i].y = l->move[i].y = y0 + (i / 2) * (th + g);
        l->cmd[i].w = l->move[i].w = tw;
        l->cmd[i].h = l->move[i].h = th;
    }
    if (what == UI_BATTLE_MOVES && s->move_w > tw) {
        /* long names (a translation's): the moves' sheet grows to the left */
        const int room = (s->px + s->pw - 6 - g) / 2, mw = s->move_w < room ? s->move_w : room;

        x0 = s->px + s->pw - 2 * mw - g;
        for (i = 0; i < 4; i++) {
            l->move[i].x = x0 + (i % 2) * (mw + g);
            l->move[i].w = mw;
        }
    }
    l->info_x = x0;
    l->info_y = y0 - 13;
    if (t->battle_layout != NULL) {
        t->battle_layout(l, what);
    }
    bt_rot_place(l, s, what, t->battle_layout != NULL);
    if (t->battle_layout != NULL) {
        if (g_bt_lv_lift > 0 && bw_input_frame_number() - g_bt_lv_frame <= 1u) {
            /* a level-up: the levelling Pokemon's plate, and the plates over
             * it, stand higher (the stats are under it) */
            int k = -1;

            for (i = 0; i < s->n && i < 3; i++) {
                if (s->own_vp[i] == g_bt_lv_vp) {
                    k = i;
                }
            }
            for (i = 0; i <= k; i++) {
                l->own[i].y -= g_bt_lv_lift;
            }
            if (k >= 0) {
                l->own_balls_y -= g_bt_lv_lift;
            }
        }
    }
}

/* The field's weather (snow, a sandstorm's grains) over the real map, under the battle's own parts: the theme's
 * backdrop too (Plasma's band under the commands, Harmonia's tile under the moves are parts of the interface; the
 * grains were drawn over them). */
void bt_weather(EidosUiCtx *c, int w, int h)
{
    if (bw_battle_view_ready_w != NULL && bw_battle_view_ready_w()) {
        ui_weather_layer(c, 0, 0, w, h, bw_input_frame_number());
    }
}

/* A battle screen's start: what it shows, its layout, and the theme's
 * backdrop under everything drawn after. */
void bt_battle_begin(EidosUiCtx *c, Shell *s, UiBattleLayout *l, int what)
{
    const UiThemeOps *t = ui_theme_active();

    s->what = what;
    bt_battle_place(c, s, l, what);
    {
        /* a phone's on-screen controller stands over the battle's parts along
         * the bottom, in every step of the battle alike: the message, the
         * player's plates, the commands, the moves */
        const EidosUiRect *parts[1 + 3 + 4 + 4];  /* msg, 3 plates, 4 commands, 4 moves */
        int i, n = 0;

        parts[n++] = &l->msg;
        for (i = 0; i < l->n_own && i < 3; i++) {
            parts[n++] = &l->own[i];
        }
        for (i = 0; i < 4; i++) {
            parts[n++] = &l->cmd[i];
        }
        for (i = 0; i < 4; i++) {
            parts[n++] = &l->move[i];
        }
        for (i = 0; i < n; i++) {
            EidosUiRect r = *parts[i];

            r.x += c->ox;
            r.y += c->oy;
            ui_touchpad_note(r);
        }
    }
    bt_weather(c, l->w, l->h);
    if (t->battle_backdrop != NULL) {
        t->battle_backdrop(c, l, what);
    }
}
extern int ov094_BTLV_EFFECT_GetCompetitorType(void) __attribute__((weak));

/* The interface's own line in the message's box. */
static void shell_prompt(EidosUiCtx *c, const UiBattleLayout *l, const char *prompt, int wide)
{
    battle_box(c, l->msg.x, l->msg.y, l->msg.w, l->msg.h, 225);
    if (wide) {
        /* wider than its place and the place is tall: two lines about the same middle */
        draw_wrapped(c, l->msg.x + 10, l->msg.y + ui_text_y(l->msg.h, UI_FONT_LARGE) - 7, l->msg.w - 16, prompt,
                     UI_FONT_LARGE, 14, 2, UI_WHITE, (s32)UI_EDGE);
    } else {
        ui_text(c, l->msg.x + 10, l->msg.y + ui_text_y(l->msg.h, UI_FONT_LARGE), prompt, UI_WHITE,
                UI_EDGE, UI_FONT_LARGE, 1);
    }
}

void bt_shell_draw(EidosUiCtx *c, const Bt *b, const Shell *s, const char *prompt,
                       int own)
{
    UiBattleLayout l;
    int vp, y, i, stack_clipped = 0;
    EidosUiRect stack_clip;

    bt_battle_place(c, s, &l, s->what);
    {
        /* every frame, plates or not: the game shows a trainer's bar
         * before any plate is up */
        int kinds[6];
        u32 t;

        (void)bt_balls_now(b, 0, kinds, &t);
        (void)bt_balls_now(b, 1, kinds, &t);
    }
    y = l.foe_y;
    for (vp = 3; vp <= 7; vp += 2) {
        u8 *poke = bt_poke_at_view(b, vp);
        MonView m;
        GaugeView gv;
        int gs;

        if (poke == NULL) {
            continue;
        }
        gs = bt_plate_read(b, vp, &gv);
        bt_mon_view(gs > 0 ? bt_gauge_poke(b, vp, poke) : poke, &m);
        if (bt_debug_on()) {
            static u32 last[8];
            const u8 *gw = rdp(b->eff, 0x1A4);
            u32 fl = gptr_ok(gw) ? rd32(gw + 0x40 + (u32)gauge_index(b, vp) * 0x80u, GAUGE_SLOT_FLAGS) : 0xFFFFFFFFu;
            u32 key = (u32)gs << 24 ^ fl ^ (u32)m.species << 8 ^ (u32)gauge_badge(b, vp);

            if (last[vp] != key) {
                last[vp] = key;
                fprintf(stderr, "eidos: plate vp %d species %d gauge %d flags %08X badge %d\n", vp,
                        m.species, gs, fl, gauge_badge(b, vp));
            }
        }
        if (gs == 0) {
            continue;
        }
        if (gs > 0) {
            m.hp = gv.hp;
            m.maxhp = gv.maxhp;
            m.level = gv.level;
            m.gender = gv.gender;
        }
        {
            int kinds[6], set = y == l.foe_y && bt_plate_with_balls(b, 1, kinds);

            /* a wild Pokemon whose species is caught: the DS's gauge marks it
             * (BTLV_GAUGE_DrawCaughtIcon: the foe's side, a wild battle) */
            ui_plate_set_caught(gs > 0 && gv.caught && ov094_BTLV_EFFECT_GetCompetitorType != NULL
                                && ov094_BTLV_EFFECT_GetCompetitorType() == 0);
            ui_plate(c, l.foe_x, y, l.foe_w, m.name, m.gender, m.level, m.hp, m.maxhp, 0, 0);
            ui_plate_set_caught(0);
            if (set) {
                ui_plate_set_balls(NULL, 0);
            }
        }
        ui_plate_status(c, l.foe_x, y, l.foe_w, m.level, gauge_badge(b, vp));
        y += l.foe_step;
    }
    /* (a mod's pop-up goes under the foes' plates when they stand at the
     * right: engine/ui/popup.c) */
    g_foe_right_bottom = l.foe_x + l.foe_w > l.w * 2 / 3 && y != l.foe_y ? y - l.foe_step + PLATE_H : 0;
    /* the foe's balls come with its plate, as yours do */
    if (y != l.foe_y) {
        bt_ballbar_draw(c, b, 1, l.foe_balls_x, l.foe_balls_y >= 0 ? l.foe_balls_y : y + 2, 0);
    }
    memset(g_bt_plate, 0, sizeof(g_bt_plate));
    if (g_bt_rot && g_bt_rot_moving && g_bt_rot_stack.h > 0) {
        /* a rotation's plates going round (plate_ease): drawn inside the stack, so the one coming round shows
         * as it slides in at the far edge */
        ui_push(c, 0, 0, &stack_clip);
        ui_clip(c, 0, g_bt_rot_stack.y - 1, l.w, g_bt_rot_stack.h + 2);
        stack_clipped = 1;
    }
    for (i = 0; i < s->n && i < 3; i++) {
        u8 *poke = bt_poke_at_view(b, s->own_vp[i]);
        MonView m;
        int num, den;
        GaugeView gv;
        int gs = bt_plate_read(b, s->own_vp[i], &gv);

        if (gs > 0) {
            poke = bt_gauge_poke(b, s->own_vp[i], poke);
        }
        bt_mon_view(poke, &m);
        if (gs > 0) {
            m.hp = gv.hp;
            m.maxhp = gv.maxhp;
            m.level = gv.level;
            m.gender = gv.gender;
            num = gv.exp;
            den = gv.expmax > 0 ? gv.expmax : 1;
            if (gv.expmax <= 0) {
                num = 0;
            }
        } else {
            bt_own_exp(poke, &num, &den);
        }
        if (g_bt_rot && g_bt_rot_role[i] != 0) {
            /* a side Pokemon's plate, small: the foe's form (no numbers, no experience) */
            num = 0;
            den = 0;
        }
        {
            int kinds[6], set = (g_bt_rot ? g_bt_rot_role[i] == 0 : i == 0) && bt_plate_with_balls(b, 0, kinds);

            ui_plate(c, l.own[i].x, l.own[i].y, l.own[i].w, m.name, m.gender, m.level, m.hp, m.maxhp, num, den);
            if (set) {
                ui_plate_set_balls(NULL, 0);
            }
        }
        ui_plate_status(c, l.own[i].x, l.own[i].y, l.own[i].w, m.level, gauge_badge(b, s->own_vp[i]));
        g_bt_plate[i].poke = poke;
        g_bt_plate[i].x = l.own[i].x;
        g_bt_plate[i].y = l.own[i].y;
        g_bt_plate[i].w = l.own[i].w;
        g_bt_plate[i].h = l.own[i].h;
    }
    if (stack_clipped) {
        ui_pop(c, 0, 0, &stack_clip);
    }
    bt_rot_draw(c, b, &l);
    /* after your plates, and only with one: your balls are part of your
     * plate (a theme may put them on it), never up before it */
    if (s->n > 0) {
        bt_ballbar_draw(c, b, 0, l.own_balls_x, l.own_balls_y, l.own_balls_right);
    }
    /* The prompt stands in the box of the game's messages (plain_run), and
     * while the game's own window holds text that text is shown: a crossfade
     * from a message to a menu then blends two equal pictures, not the
     * message and the prompt a line apart.  `own`: the interface's line even
     * then (a prompt the game does not print). */
    if (prompt != NULL) {
        /* wider than its place and the place is tall: the interface's line, on two lines (the
         * game's own picture of it is one line and would be cut) */
        int wide = ui_text_w(prompt, UI_FONT_LARGE) > l.msg.w - 16 && l.msg.h >= 34;

        if (own || wide || !bt_draw_battle_message(c, b, l.msg.x, l.msg.y, l.msg.w, l.msg.h)) {
            shell_prompt(c, &l, prompt, wide);
        }
    }
}

/* The preview's plates and words (--preview-serve), in the places of a battle's message. */
void bt_preview_shell(EidosUiCtx *c, const BwPreviewPlate mon[2][2], int plates, const char *words)
{
    const int rot = g_bt_rot;
    UiBattleLayout l;
    Shell sh;
    int p, n, y;

    memset(&sh, 0, sizeof sh);
    shell_column(c, &sh);
    for (p = 0; p < 2; p++) {
        if (mon[0][p].there) {
            sh.own_vp[sh.n++] = 2 + 2 * p;
        }
    }
    sh.top = shell_top(c, sh.n);
    g_bt_rot = 0;
    bt_battle_begin(c, &sh, &l, UI_BATTLE_MESSAGE);
    for (p = 0, n = 0, y = l.foe_y; plates && p < 4; p++) {
        /* (in a double the foes stand the other way round: their plates go from the left as they stand) */
        const int foe = p < 2;
        const BwPreviewPlate *m = &mon[foe][foe ? 1 - p : p - 2];
        char name[40];
        const int x = foe ? l.foe_x : l.own[n].x, w = foe ? l.foe_w : l.own[n].w, at = foe ? y : l.own[n].y;

        if (!m->there) {
            continue;
        }
        species_name(m->species, name, (int)sizeof name);
        ui_plate(c, x, at, w, name, m->gender, m->level, m->hp, m->maxhp, 0, foe ? 0 : 1);
        ui_plate_status(c, x, at, w, m->level, -1);
        y += foe ? l.foe_step : 0;
        n += !foe;
    }
    if (words[0] != '\0') {
        shell_prompt(c, &l, words, ui_text_w(words, UI_FONT_LARGE) > l.msg.w - 16 && l.msg.h >= 34);
    }
    g_bt_rot = rot;
}

/* A theme counts the frames since the commands came up by the calls of its backdrop, and has the buttons rise in the first
 * ones: `n` calls that draw nothing. */
static void backdrop_quiet(EidosUiCtx *c, const UiBattleLayout *l, int what, int n)
{
    const EidosUiRect clip = c->clip;

    c->clip.w = c->clip.h = 0;
    while (n-- > 0) {
        ui_theme_active()->battle_backdrop(c, l, what);
    }
    c->clip = clip;
}

/*
 * A wild battle of a made-up player (engine/ui/title/style_plain.h) on its
 * commands, the first one chosen: one Pokemon a side and no battle behind it.
 * A wild battle shows no row of balls.
 */
int bt_command_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon)
{
    const UiThemeOps *t = ui_theme_active();
    const int rot = g_bt_rot, free_y = g_foe_right_bottom;
    char prompt[96];
    UiBattleLayout l;
    Shell sh;

    memset(&sh, 0, sizeof sh);
    shell_column(c, &sh);
    sh.n = 1;
    sh.own_vp[0] = 2;
    sh.top = shell_top(c, 1);
    g_bt_rot = 0;
    sh.what = UI_BATTLE_COMMANDS;
    bt_battle_place(c, &sh, &l, sh.what);
    if (t->battle_backdrop != NULL) {
        backdrop_quiet(c, &l, sh.what, 30);     /* (they stand) */
        t->battle_backdrop(c, &l, sh.what);
    }
    bt_commands_draw(c, &l, 0);

    ui_plate(c, l.foe_x, l.foe_y, l.foe_w, mon[6].name, s->foe.gender, s->foe.level, mon[6].hp, mon[6].maxhp, 0, 0);
    ui_plate_status(c, l.foe_x, l.foe_y, l.foe_w, s->foe.level, -1);

    ui_plate(c, l.own[0].x, l.own[0].y, l.own[0].w, mon[0].name, s->party[0].gender, s->party[0].level, mon[0].hp,
             mon[0].maxhp, 2, 5);
    ui_plate_status(c, l.own[0].x, l.own[0].y, l.own[0].w, s->party[0].level, -1);
    bt_prompt_for(mon[0].name, prompt, (int)sizeof prompt);
    if (ui_text_w(prompt, UI_FONT_LARGE) > l.msg.w - 16 && l.msg.h >= 34) {
        shell_prompt(c, &l, prompt, 1);
    } else {
        /* where the game's own letters stand (bt_draw_battle_message): the first of its window's two lines of 16 */
        battle_box(c, l.msg.x, l.msg.y, l.msg.w, l.msg.h, 225);
        ui_text(c, l.msg.x + 10, l.msg.y + ui_text_y(l.msg.h, UI_FONT_LARGE) - 8, prompt, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    }
    bt_commands_hints(c, 0);
    if (t->battle_backdrop != NULL) {
        backdrop_quiet(c, &l, UI_BATTLE_MESSAGE, 1);    /* a battle's commands rise again */
    }
    g_bt_rot = rot;
    g_foe_right_bottom = free_y;
    return 1;
}
