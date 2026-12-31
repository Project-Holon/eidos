/*
 * engine/ui/multiplayer_pages.c -- the Multiplayer screen as a theme's
 * pages (pages/multiplayer.h), from the port's own model (settings_ui.h's
 * Multiplayer part) and the session (mp.h).  The focus, the keys and the
 * acts are the recipe's (recipe_multiplayer.c): a page's spots become its
 * targets, so the arrows go by where the theme put things.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "input.h"
#include "settings_ui.h"
#include "mp.h"
#include "avatar.h"
#include "ui_lang.h"
#include "pc_page.h"
#include "menus/menus.h"
#include "multiplayer_pages.h"
#include "game_numbers.h"

extern const char *eidos_settings_net_name(void);
extern const char *bw_mod_net_shown_name(const char *typed);
extern const char *eidos_settings_session_join_code(void);
extern int eidos_settings_has_clipboard(void);


static u32 g_seen, g_since;
static int g_shown = -1;
static int g_top;               /* your games: the first row in view           */
static int g_first;             /* the page's one list of rows: the same      */

static void upper(char *out, size_t cap, const char *s)
{
    size_t i;

    for (i = 0; s[i] != '\0' && i + 1 < cap; i++) {
        out[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 'a' + 'A' : s[i]);
    }
    out[i] = '\0';
}

/* The part every page starts with. */
static void page_in(EidosUiCtx *c, const EidosUiFrame *in, UiPageIn *p, UiPageTop *top, const char *title, const char *right)
{
    static char clock[8];

    ui_page_in(c, in, p);
    p->age = in->frame - g_since;
    p->closing = UI_NEVER;
    ui_page_top(top, title, right, clock, (int)sizeof clock);
}

static void hints_of(UiPageHints *h, const char *back)
{
    h->n = 0;
    h->right = "";
    ui_page_hint(h, "A", ui_tr("Choose"));
    ui_page_hint(h, "B", back);
}

static const char *notice(void)
{
    static char said[96];

    return eidos_sui_mp_status(said, (int)sizeof said) ? said : "";
}

static const char *my_name(int *named)
{
    const char *name = bw_mod_net_shown_name(eidos_settings_net_name());

    *named = name != NULL;
    return *named ? name : ui_tr("Choose a name");
}

/* The trainer card's picture in the look the player chose for playing together (a plain game does not show it). */
static const UiImage *my_figure(void)
{
    AvatarLook look;
    u8 bytes[AVATAR_LOOK_BYTES];

    avatar_look(&look);
    avatar_look_bytes(bytes);
    avatar_card_owner(0, bytes);
    if (PIC_STALE(look.body)) {
        menu_pic_load(look.body);
    }
    return g_menu_pic_ok == 1 ? &g_menu_pic_im : NULL;
}

/* The figure of the field, turning through the four ways as it walks. */
static const UiImage *my_walker(u32 frame)
{
    static const int dirs[4] = { 0, 3, 1, 2 };
    AvatarLook look;

    avatar_look(&look);
    return ui_overworld_look(&look, dirs[(frame / 96) & 3], (int)((frame / 10) & 3));
}

/* ---- the ways to play, and the player's games ---- */

typedef struct ActOf {
    int act, arg;
} ActOf;

static void add_act(UiTogetherPage *m, ActOf *of, int kind, const char *label, const char *line, const char *foot, int on, int act, int arg)
{
    UiTogetherAct *a = &m->act[m->n_act];

    if (m->n_act >= UI_TOGETHER_ACTS) {
        return;
    }
    a->kind = kind;
    a->label = label;
    a->line = line;
    a->foot = foot;
    a->on = on;
    of[m->n_act].act = act;
    of[m->n_act].arg = arg;
    if (mp_at(act, arg)) {
        m->cur_act = m->n_act;
    }
    m->n_act++;
}

static u32 kind_colour(int kind)
{
    return kind == EIDOS_SUI_GAME_WORLD ? 0xF2B33Du : kind == EIDOS_SUI_GAME_SOLO ? 0xA6F24Au : kind == EIDOS_SUI_GAME_ROOM ? 0xC58BFFu : 0x35D0F0u;
}

static void game_line(const EidosSuiGame *g, char *t, size_t n)
{
    const char *kind = ui_tr(g->kind == EIDOS_SUI_GAME_WORLD ? "Multiworld" : g->kind == EIDOS_SUI_GAME_SOLO ? "Solo"
                             : g->kind == EIDOS_SUI_GAME_ROOM ? "Archipelago" : "Co-op");

    if (!g->ok) {
        snprintf(t, n, ui_trf("Needs %s"), g->owner[0] != '\0' ? g->owner : ui_tr("its mod"));
    } else if (g->kind == EIDOS_SUI_GAME_COOP) {
        snprintf(t, n, ui_trf("%s: new code each time"), kind);
    } else if (g->code[0] != '\0') {
        const int room = g->kind == EIDOS_SUI_GAME_ROOM;

        snprintf(t, n, room ? ui_trf("%s: room port %s") : ui_trf("%s: world %s"), kind, room && strncmp(g->code, "AP", 2) == 0 ? g->code + 2 : g->code);
    } else {
        snprintf(t, n, "%s", g->kind == EIDOS_SUI_GAME_SOLO ? ui_tr("Solo: on this device") : kind);
    }
}

static void together(EidosUiCtx *c, const EidosUiFrame *in)
{
    static UiTogetherPage page;
    static EidosSuiGame games[UI_TOGETHER_GAMES];
    static char lines[UI_TOGETHER_GAMES][96], version[40];
    UiTogetherPage *m = &page;
    ActOf of[UI_TOGETHER_ACTS];
    const int modes = eidos_sui_mp_modes(), sel = mp_goes_to(EIDOS_SUI_MP_ACT_CONTINUE);
    int i;

    snprintf(version, sizeof version, "eidos %s", bw_mp_version());
    page_in(c, in, &m->in, &m->top, ui_tr("PLAY TOGETHER"), version);
    m->n_act = 0;
    m->cur_act = -1;
    add_act(m, of, UI_TOGETHER_HOST, ui_tr("Co-op Adventure"), ui_tr("Host a new co-op game."), ui_tr("Up to 16 players"), 1, EIDOS_SUI_MP_ACT_COOP_NEW, 0);
    for (i = 0; i < modes && i < 3; i++) {
        const char *id, *title = "", *line = "";
        const int off = eidos_sui_mp_mode_info(i, &id, &title, &line);

        add_act(m, of, UI_TOGETHER_MODE, title, line, off ? ui_tr("Not in this version") : ui_tr("Your own save"), !off, EIDOS_SUI_MP_ACT_MODE, i);
    }
    if (bw_mp_game_count() > 0) {
        add_act(m, of, UI_TOGETHER_RESTORE, ui_tr("Restore From Your Save"), ui_tr("Copy your save into a co-op game."), ui_tr("Your save is unchanged"), 1,
                EIDOS_SUI_MP_ACT_RESTORE, 0);
    }
    add_act(m, of, UI_TOGETHER_CODE, ui_tr("Enter code"), ui_tr("Co-op code, world code, or room port."), "", 1, EIDOS_SUI_MP_ACT_JOIN, 0);
    if (eidos_settings_has_clipboard()) {
        add_act(m, of, UI_TOGETHER_PASTE, ui_tr("Paste code"), ui_tr("Join with the copied code."), "", 1, EIDOS_SUI_MP_ACT_PASTE, 0);
    }
    add_act(m, of, UI_TOGETHER_LOOK, ui_tr("Name and look"), ui_tr("How others see you"), "", 1, TR_OPEN, 0);
    add_act(m, of, UI_TOGETHER_BACK, ui_tr("Back"), "", "", 1, TR_LEAVE, 0);

    m->games_label = ui_tr("YOUR GAMES");
    m->none = ui_tr("No games yet.");
    m->total = eidos_sui_mp_games();
    m->seen = ui_clamp(m->seen, 1, UI_TOGETHER_GAMES);
    mp_games_are(m->total);
    g_top -= m->list.r.w > 0 ? eidos_ui_wheel(ui_spot_box(&m->list)) : 0;
    if (sel >= 0) {
        g_top = ui_clamp(g_top, sel - m->seen + 1, sel);
    }
    g_top = ui_clamp(g_top, 0, ui_max(0, m->total - m->seen));
    m->first = g_top;
    m->cur_game = -1;
    for (m->n = 0; m->n < m->seen && g_top + m->n < m->total; m->n++) {
        UiTogetherGame *g = &m->game[m->n];
        EidosSuiGame *sui = &games[m->n];

        if (eidos_sui_mp_game(g_top + m->n, sui) != 0) {
            break;
        }
        game_line(sui, lines[m->n], sizeof lines[0]);
        g->title = sui->title;
        g->line = lines[m->n];
        g->badge = sui->host ? ui_tr("HOST") : ui_tr("JOINED");
        g->rgb = kind_colour(sui->kind);
        g->on = sui->ok;
        if (mp_at(EIDOS_SUI_MP_ACT_CONTINUE, g_top + m->n)) {
            m->cur_game = m->n;
        }
    }
    m->me_label = ui_tr("YOUR TRAINER");
    m->me = my_name(&m->named);
    m->figure = my_figure();
    m->walker = my_walker(in->frame);
    m->code_label = ui_tr("CODE");
    m->pointer = pc_page_pointer();
    m->notice = notice();
    hints_of(&m->hints, ui_tr("Back"));
    ui_theme_pages()->together(c, m);
    (void)ui_page_hints_input(&m->hints);
    for (i = 0; i < m->n_act; i++) {
        mp_spot(&m->act[i].spot, of[i].act, of[i].arg, m->act[i].on);
    }
    for (i = 0; i < m->n; i++) {
        mp_spot(&m->game[i].spot, EIDOS_SUI_MP_ACT_CONTINUE, m->first + i, m->game[i].on);
    }
    if (ui_spot_hit(&m->code_spot) & EIDOS_UI_CLICK) {
        mp_act(EIDOS_SUI_MP_ACT_JOIN, 0);
    }
}

/* ---- the player's look ---- */

int mp_look_parts(int part[5])
{
    static const u8 order[AVATAR_PARTS] = { AVATAR_PART_HAIR, AVATAR_PART_ACCENT, AVATAR_PART_VISOR, AVATAR_PART_PANTS, AVATAR_PART_SKIN };
    int i, n = 0;

    for (i = 0; i < AVATAR_PARTS; i++) {
        if (avatar_choice_count(order[i]) > 0) {
            part[n++] = order[i] + 1;
        }
    }
    return n;
}

const char *mp_look_label(int part)
{
    static const char *const label[1 + AVATAR_PARTS] = { "Trainer", "Hair", "Outfit", "Trousers", "Skin", "Visor and shoes" };

    return ui_tr(label[part]);
}

u8 *mp_look_choice(AvatarLook *l, int part)
{
    u8 *const at[1 + AVATAR_PARTS] = { &l->body, &l->hair, &l->accent, &l->pants, &l->skin, &l->visor };

    return at[part];
}

const char *mp_hero_name(int body)
{
    static const char *const name[2] = GAME_HERO_NAMES;

    return ui_tr(name[body != 0]);
}

static void shade_choose(int part, int id)
{
    AvatarLook l;

    avatar_look(&l);
    *mp_look_choice(&l, part) = (u8)id;
    avatar_set_look(&l);
    eidos_ui_sound(0x548);
}

static void look(EidosUiCtx *c, const EidosUiFrame *in)
{
    static UiLookPage page;
    static char version[40];
    static int was = -1;
    static u32 since;
    UiLookPage *m = &page;
    AvatarLook l;
    int part[UI_LOOK_ROWS] = { -1, 0 };         /* a row's part, as TR_BODY counts them; -1: the name */
    int i, j, hint, clicked = 0;

    avatar_look(&l);
    snprintf(version, sizeof version, "eidos %s", bw_mp_version());
    page_in(c, in, &m->in, &m->top, ui_tr("YOUR TRAINER"), version);
    m->others = ui_tr("How others see you");
    m->me = my_name(&m->named);
    m->figure = my_figure();
    m->walker = my_walker(in->frame);
    m->n_row = UI_LOOK_COLOURS + mp_look_parts(part + UI_LOOK_COLOURS);
    m->cur = mp_at(TR_NAME, -1) ? UI_LOOK_NAME : mp_at(TR_DONE, -1) ? UI_LOOK_DONE : -1;
    for (i = 0; i < m->n_row; i++) {
        UiLookRow *r = &m->row[i];

        r->n = r->chosen = 0;
        r->label = i == UI_LOOK_NAME ? ui_tr("Name") : mp_look_label(part[i]);
        if (i == UI_LOOK_NAME) {
            r->value = m->me;
            continue;
        }
        if (mp_at(TR_BODY + part[i], -1)) {
            m->cur = i;
        }
        if (i == UI_LOOK_BODY) {
            r->value = mp_hero_name(l.body);
            continue;
        }
        r->chosen = *mp_look_choice(&l, part[i]);
        r->value = ui_tr(avatar_choice_name(part[i] - 1, r->chosen));
        r->n = ui_min(avatar_choice_count(part[i] - 1), UI_LOOK_SHADES);
        for (j = 0; j < r->n; j++) {
            r->shade[j] = avatar_choice_rgb(l.body, part[i] - 1, j);
        }
    }
    if (m->cur != was) {
        was = m->cur;
        since = in->frame;
    }
    m->cur_age = in->frame - since;
    m->done = ui_tr("Done");
    m->notice = notice();
    hints_of(&m->hints, ui_tr("Back"));
    ui_theme_pages()->look(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if (hint == 1) {
        mp_act(TR_DONE, 0);             /* B is the page's own here, not the screen's */
    } else {
        (void)ui_page_hints_input(&m->hints);
    }
    for (i = UI_LOOK_COLOURS; i < m->n_row; i++) {
        for (j = 0; j < m->row[i].n; j++) {
            if (ui_spot_hit(&m->row[i].shades[j]) & EIDOS_UI_CLICK) {
                shade_choose(part[i], j);
                clicked = i;
            }
        }
    }
    for (i = 0; i < m->n_row; i++) {
        /* (a colour that was touched is chosen, the row does not step on as well) */
        if (i != clicked || i == 0) {
            mp_spot(&m->row[i].spot, i == UI_LOOK_NAME ? TR_NAME : TR_BODY + part[i], 0, 1);
        } else {
            UiSpot still = m->row[i].spot;

            mp_spot_still(&still, TR_BODY + part[i], 0);
        }
    }
    mp_spot(&m->done_spot, TR_DONE, 0, 1);
}

/* ---- the lists before a game ---- */

static char (*g_kept)[BW_MP_GAME_NAME_MAX];     /* the co-op games, grown to hold them all */
static int g_kept_cap;
static int g_list_n, g_list_restore;            /* the list the page shows: its games, which of the two */

static int kept_games(void)
{
    int n = g_kept != NULL ? bw_mp_game_list(g_kept, g_kept_cap) : 0;

    if (n >= g_kept_cap) {
        const int all = bw_mp_game_count();

        if (all > g_kept_cap) {
            char (*grown)[BW_MP_GAME_NAME_MAX] = (char (*)[BW_MP_GAME_NAME_MAX])realloc(g_kept, (size_t)all * BW_MP_GAME_NAME_MAX);

            if (grown != NULL) {
                g_kept = grown;
                g_kept_cap = all;
                n = bw_mp_game_list(g_kept, g_kept_cap);
            }
        }
    }
    return ui_max(0, n);
}

/* "+ New game", the games, "Restore From Your Save"; the list to restore from holds the games alone */
static int list_total(void)
{
    return g_list_restore ? g_list_n : 1 + g_list_n + (g_list_n > 0);
}

static ActOf list_act(int i)
{
    ActOf o = { EIDOS_SUI_MP_ACT_NEW_GAME, 0 };

    if (g_list_restore) {
        o.act = EIDOS_SUI_MP_ACT_RESTORE_GAME;
        o.arg = i;
    } else if (i > g_list_n) {
        o.act = EIDOS_SUI_MP_ACT_RESTORE;
    } else if (i > 0) {
        o.act = EIDOS_SUI_MP_ACT_GAME;
        o.arg = i - 1;
    }
    return o;
}

int mp_list_next(int act, int arg, int d, int *next_act, int *next_arg)
{
    const int all = list_total();
    int i;

    if (g_shown != EIDOS_SUI_MP_HOST && g_shown != EIDOS_SUI_MP_RESTORE) {
        return 0;
    }
    for (i = 0; i < all && (list_act(i).act != act || list_act(i).arg != arg); i++) {
    }
    if (i >= all || i + d < 0 || i + d >= all) {
        return 0;
    }
    *next_act = list_act(i + d).act;
    *next_arg = list_act(i + d).arg;
    return 1;
}

static void play_list(EidosUiCtx *c, const EidosUiFrame *in, int restore)
{
    static UiPlayListPage page;
    UiPlayListPage *m = &page;
    const char *said = restore ? eidos_sui_mp_restore_said() : NULL;
    int i;

    g_list_n = kept_games();
    g_list_restore = restore;
    page_in(c, in, &m->in, &m->top, ui_tr("CO-OP ADVENTURE"), ui_tr(restore ? "Restore From Your Save" : "Host a game"));
    m->label = ui_tr(restore ? "CHOOSE A GAME TO RESTORE" : "YOUR MULTIPLAYER GAMES, NEWEST FIRST");
    m->total = list_total();
    m->seen = ui_clamp(m->seen, 1, UI_PLAY_ROWS);
    g_first -= m->list.r.w > 0 ? eidos_ui_wheel(ui_spot_box(&m->list)) : 0;
    for (i = 0; i < m->total; i++) {
        if (mp_goes_to(list_act(i).act) == list_act(i).arg) {
            g_first = ui_clamp(g_first, i - m->seen + 1, i);
        }
    }
    g_first = ui_clamp(g_first, 0, ui_max(0, m->total - m->seen));
    m->first = g_first;
    m->cur = -1;
    for (m->n = 0; m->n < m->seen && m->first + m->n < m->total; m->n++) {
        const ActOf of = list_act(m->first + m->n);
        UiPlayRow *r = &m->row[m->n];

        memset(r, 0, sizeof *r);
        r->strong = of.act == EIDOS_SUI_MP_ACT_NEW_GAME || of.act == EIDOS_SUI_MP_ACT_RESTORE;
        r->title = of.act == EIDOS_SUI_MP_ACT_NEW_GAME ? ui_tr("+ New game")
                   : of.act == EIDOS_SUI_MP_ACT_RESTORE ? ui_tr("Restore From Your Save") : g_kept[of.arg];
        r->line = ui_tr(of.act == EIDOS_SUI_MP_ACT_NEW_GAME ? "Everyone starts a fresh save."
                        : of.act == EIDOS_SUI_MP_ACT_RESTORE ? "Copy your save into a co-op game."
                        : restore ? "Copy your save and host" : "Re-host with a new code");
        m->cur = mp_at(of.act, of.arg) ? m->n : m->cur;
    }
    m->how_label = ui_tr("HOW IT WORKS");
    m->how = restore ? ui_tr("Copies the Continue card save without changing it. The previous co-op save is backed up "
                             "alongside it, and other players' saves are kept.")
                     : ui_tr("Your game keeps everyone's save. The relay gives a new code each time you host. "
                             "Multiplayer games use save slots too.");
    m->error = said != NULL && said[0] != '\0' ? ui_tr(said) : "";
    m->figure = my_figure();
    m->walker = my_walker(in->frame);
    m->notice = notice();
    hints_of(&m->hints, ui_tr("Back"));
    ui_theme_pages()->play_list(c, m);
    (void)ui_page_hints_input(&m->hints);
    for (i = 0; i < m->n; i++) {
        mp_spot(&m->row[i].spot, list_act(m->first + i).act, list_act(m->first + i).arg, 1);
    }
}

/* ---- rows with values ---- */

static void options(EidosUiCtx *c, const EidosUiFrame *in, int shown)
{
    static UiPlayOptionsPage page;
    static char label[UI_PLAY_OPTIONS + 1][96], value[UI_PLAY_OPTIONS + 1][96], group[UI_PLAY_OPTIONS][64], title[64], sub[96];
    static const int kinds[] = { UI_PLAY_OPTION_ACT, UI_PLAY_OPTION_VALUE, UI_PLAY_OPTION_TEXT, UI_PLAY_OPTION_ACT, UI_PLAY_OPTION_INFO };
    UiPlayOptionsPage *m = &page;
    int at[UI_PLAY_OPTIONS], go = -1;
    const int all = eidos_sui_mp_rows(), want = mp_goes_to_row();
    const char *line = "", *t = "", *head, *help = "", *last = "";
    int i, k, place = -1;

    if (shown == EIDOS_SUI_MP_MODE) {
        (void)eidos_sui_mp_mode_info(-1, NULL, &t, &line);
        upper(title, sizeof title, t);
        page_in(c, in, &m->in, &m->top, title, eidos_sui_mp_mode_owner());
        m->label = ui_tr("OPTIONS");
        m->how_label = ui_tr("HOW IT WORKS");
        m->how = line;
    } else if (shown == EIDOS_SUI_MP_ROOM) {
        page_in(c, in, &m->in, &m->top, ui_tr("ARCHIPELAGO ROOM"), ui_tr("Join"));
        m->label = ui_tr("ROOM");
        m->how_label = ui_tr("ARCHIPELAGO");
        m->how = ui_tr("Cross-game room generated by the host from each player's options file. Items you find "
                       "can go to other games, and theirs to yours.");
    } else {
        const char *code = eidos_settings_session_join_code();

        snprintf(sub, sizeof sub, ui_trf("World %s"), code != NULL ? code : "");
        page_in(c, in, &m->in, &m->top, ui_tr("JOIN WORLD"), sub);
        m->label = ui_tr("WORLD RULES");
        m->how_label = ui_tr("JOINING");
        m->how = ui_tr("Everyone plays on their own save. Items you find go to other players. The world's "
                       "creator set these rules.");
    }
    /* where the chosen row stands among those that are not the button */
    for (i = 0, m->total = 0; i < all; i++) {
        k = eidos_sui_mp_row(i, label[0], (int)sizeof label[0], value[0], (int)sizeof value[0]);
        if (k == EIDOS_SUI_MP_ROW_START) {
            go = i;
        } else if (k >= 0) {
            place = i == want ? m->total : place;
            m->total++;
        }
    }
    m->seen = ui_clamp(m->seen, 2, UI_PLAY_OPTIONS);
    g_first -= m->list.r.w > 0 ? eidos_ui_wheel(ui_spot_box(&m->list)) : 0;
    if (place >= 0) {
        g_first = ui_clamp(g_first, place - m->seen + 1, place);
    } else if (want >= 0 && want == go) {
        g_first = m->total;
    }
    g_first = ui_clamp(g_first, 0, ui_max(0, m->total - m->seen));
    m->first = g_first;
    m->n = 0;
    m->cur = -1;
    for (i = 0, place = 0; i < all && m->n < m->seen; i++) {
        UiPlayOption *r = &m->row[m->n];

        k = eidos_sui_mp_row(i, label[m->n], (int)sizeof label[0], value[m->n], (int)sizeof value[0]);
        if (k < 0 || k == EIDOS_SUI_MP_ROW_START) {
            continue;
        }
        head = "";
        (void)eidos_sui_mp_row_extra(i, &head, NULL, NULL);
        snprintf(group[m->n], sizeof group[0], "%s", head != NULL && strcmp(head, last) != 0 ? head : "");
        last = head != NULL ? head : "";
        if (place++ < m->first) {
            continue;
        }
        memset(r, 0, sizeof *r);
        r->kind = kinds[k];
        r->group = group[m->n];
        r->label = label[m->n];
        r->value = value[m->n];
        r->on = 1;
        at[m->n] = i;
        m->cur = mp_at(MP_ROW + i, -1) ? m->n : m->cur;
        m->n++;
    }
    memset(&m->go, 0, sizeof m->go);
    m->go.label = m->go.value = m->go.group = "";
    m->go.kind = UI_PLAY_OPTION_ACT;
    m->go_cur = 0;
    if (go >= 0) {
        int ok = 1;

        (void)eidos_sui_mp_row(go, label[UI_PLAY_OPTIONS], (int)sizeof label[0], value[UI_PLAY_OPTIONS], (int)sizeof value[0]);
        (void)eidos_sui_mp_row_extra(go, NULL, NULL, &ok);
        m->go.label = label[UI_PLAY_OPTIONS];
        m->go.value = value[UI_PLAY_OPTIONS];
        m->go.on = ok;
        m->go_cur = mp_at(MP_ROW + go, -1);
    }
    i = m->go_cur ? go : m->cur >= 0 ? at[m->cur] : -1;
    m->help_label = m->go_cur ? m->go.label : m->cur >= 0 ? m->row[m->cur].label : "";
    if (i >= 0) {
        (void)eidos_sui_mp_row_extra(i, NULL, &help, NULL);
    }
    m->help = help != NULL ? help : "";
    m->empty = m->total == 0 && shown == EIDOS_SUI_MP_MODE ? ui_tr("This mode has no options.") : "";
    m->notice = notice();
    hints_of(&m->hints, ui_tr("Back"));
    ui_theme_pages()->play_options(c, m);
    (void)ui_page_hints_input(&m->hints);
    for (i = 0; i < m->n; i++) {
        UiPlayOption *r = &m->row[i];
        const int less = r->kind == UI_PLAY_OPTION_VALUE && (ui_spot_hit(&r->less) & EIDOS_UI_CLICK);
        const int more = r->kind == UI_PLAY_OPTION_VALUE && (ui_spot_hit(&r->more) & EIDOS_UI_CLICK);

        if (r->kind == UI_PLAY_OPTION_INFO) {
            continue;
        }
        if (less || more) {
            mp_spot_still(&r->spot, MP_ROW + at[i], eidos_sui_mp_row(at[i], sub, (int)sizeof sub, title, (int)sizeof title));
            eidos_sui_mp_row_act(at[i], less ? EIDOS_SUI_ZONE_DEC : EIDOS_SUI_ZONE_INC);
        } else {
            mp_spot(&r->spot, MP_ROW + at[i], r->kind == UI_PLAY_OPTION_VALUE ? EIDOS_SUI_MP_ROW_VALUE : r->kind == UI_PLAY_OPTION_TEXT ? EIDOS_SUI_MP_ROW_TEXT
                                              : EIDOS_SUI_MP_ROW_ACTION, 1);
        }
    }
    if (go >= 0) {
        mp_spot(&m->go.spot, MP_ROW + go, EIDOS_SUI_MP_ROW_START, m->go.on);
    }
}

static void joining(EidosUiCtx *c, const EidosUiFrame *in, int shown)
{
    static UiJoiningPage page;
    static char words[96];
    UiJoiningPage *m = &page;
    const char *code = eidos_settings_session_join_code();

    page_in(c, in, &m->in, &m->top, ui_tr("PLAY TOGETHER"), ui_tr("Connecting"));
    if (shown == EIDOS_SUI_MP_JOIN && code != NULL && code[0] != '\0') {
        snprintf(words, sizeof words, ui_trf("Joining %s"), code);
    } else {
        snprintf(words, sizeof words, "%s", ui_tr("Contacting relay"));
    }
    m->words = words;
    m->figure = my_figure();
    m->walker = my_walker(in->frame);
    m->notice = notice();
    m->hints.n = 0;
    m->hints.right = "";
    ui_page_hint(&m->hints, "B", ui_tr("Back"));
    ui_theme_pages()->joining(c, m);
    (void)ui_page_hints_input(&m->hints);
}

/* ---- the lobby ---- */

static void lobby(EidosUiCtx *c, const EidosUiFrame *in)
{
    static const char *const state_word[] = { "Here", "Missing", "Mods differ", "Other version" };
    static const char *const what[UI_LOBBY_CHECKS] = { "Everyone is here", "Same eidos version", "Multiplayer mods match", "Same game per save" };
    static UiLobbyPage page;
    static BwMpPlayer p[BW_MP_PLAYERS_MAX];
    static char name[UI_LOBBY_PLAYERS][96], rl[UI_LOBBY_RULES][64], rv[UI_LOBBY_RULES][64], words[128];
    UiLobbyPage *m = &page;
    const char *ver = bw_mp_version(), *game = bw_mp_game(), *code = bw_mp_code(), *mods = "", *host_name = ui_tr("the host");
    const char *block = bw_mp_is_host() ? bw_mp_start_blocker() : NULL;
    int here = 0, same = 0, match = 0, i, rule_at[UI_LOBBY_RULES], rows = eidos_sui_mp_rows(), place = -1, named;
    const int want = mp_goes_to_row(), count = ui_min((int)bw_mp_player_count(), UI_LOBBY_PLAYERS);

    const int waits = bw_mp_state() == BW_MP_LOBBY;     /* the game has not begun: B leads back to the hub */
    const char *ask, *help, *answer[2];
    static char asked[320];
    static int chosen = -1;
    static u32 since;
    int to;

    m->host = bw_mp_is_host() != 0;
    page_in(c, in, &m->in, &m->top, game != NULL && game[0] != '\0' ? game : ui_tr("CO-OP ADVENTURE"),
            m->host ? ui_tr("Hosting") : ui_tr("Co-op Adventure"));
    for (m->n = 0; m->n < count && bw_mp_player_at((u32)m->n, &p[m->n]) == 0; m->n++) {
        const BwMpPlayer *q = &p[m->n];
        UiLobbyPlayer *o = &m->player[m->n];
        const int other = q->version[0] != '\0' && strcmp(q->version, ver) != 0;
        AvatarLook l;

        here += q->connected != 0;
        match += q->mods_ok != 0;
        same += !other;
        if (q->peer == 1u) {
            host_name = q->name;
            mods = q->mods;
        } else if (m->n == 0) {
            mods = q->mods;
        }
        avatar_look_from_bytes(q->look, &l);
        o->figure = ui_overworld_look(&l, 0, q->connected ? (int)((in->frame / 12 + (u32)m->n) & 3) : 0);
        o->state = !q->connected ? UI_PLAYER_MISSING : !q->mods_ok ? UI_PLAYER_MODS : other ? UI_PLAYER_VERSION : UI_PLAYER_HERE;
        o->state_word = ui_tr(state_word[o->state]);
        snprintf(name[m->n], sizeof name[0], "%s%s", q->name, q->peer == 1u ? ui_tr(" (host)") : "");
        o->name = name[m->n];
    }
    m->open = ui_tr("Open");
    m->checks_label = ui_tr("START CHECKLIST");
    for (i = 0; i < UI_LOBBY_CHECKS; i++) {
        m->check[i].what = ui_tr(what[i]);
    }
    m->check[0].ok = here == m->n;
    m->check[1].ok = same == m->n;
    m->check[2].ok = match == m->n;
    m->check[3].ok = !m->host || (bw_mp_start_blocker_kind() != BW_MP_BLOCK_SAVE_GAME && bw_mp_start_blocker_kind() != BW_MP_BLOCK_OTHER_PAIR);
    m->rules_label = m->host ? ui_tr("RULES") : ui_tr("HOST RULES");
    m->no_rules = ui_tr("No multiplayer mods. Default rules apply.");
    /* the mods' rules, or else the mods' names: the rows from `first` on that the page has room for */
    m->seen = ui_clamp(m->seen, 1, UI_LOBBY_RULES);
    for (i = 0, m->total = 0; i < rows; i++) {
        if (eidos_sui_mp_row(i, rl[0], (int)sizeof rl[0], rv[0], (int)sizeof rv[0]) == EIDOS_SUI_MP_ROW_VALUE) {
            place = i == want ? m->total : place;
            m->total++;
        }
    }
    named = m->total == 0;
    for (i = 0; named && mods != NULL && mods[i] != '\0'; i++) {
        m->total += i == 0 || mods[i - 1] == ';';
    }
    g_first -= m->list.r.w > 0 ? eidos_ui_wheel(ui_spot_box(&m->list)) : 0;
    if (place >= 0) {
        g_first = ui_clamp(g_first, place - m->seen + 1, place);
    }
    g_first = ui_clamp(g_first, 0, ui_max(0, m->total - m->seen));
    m->first = g_first;
    m->n_rule = 0;
    for (i = 0, place = 0; !named && i < rows && m->n_rule < m->seen; i++) {
        const int k = m->n_rule;

        if (eidos_sui_mp_row(i, rl[k], (int)sizeof rl[0], rv[k], (int)sizeof rv[0]) == EIDOS_SUI_MP_ROW_VALUE && place++ >= m->first) {
            rv[k][0] = (char)(rv[k][0] >= 'a' && rv[k][0] <= 'z' ? rv[k][0] - 'a' + 'A' : rv[k][0]);    /* "on" as "On", beside "Off" */
            m->rule[k].cur = m->host && mp_at(MP_ROW + i, -1);
            rule_at[m->n_rule++] = i;
        }
    }
    for (place = 0; named && m->total > 0 && *mods != '\0' && m->n_rule < m->seen; place++) {
        const size_t len = strcspn(mods, ";"), key = strcspn(mods, "=;");

        if (place >= m->first) {
            snprintf(rl[m->n_rule], sizeof rl[0], "%.*s", (int)(key < 60 ? key : 60), mods);
            rv[m->n_rule][0] = '\0';
            m->rule[m->n_rule++].cur = 0;
        }
        mods += len + (mods[len] == ';');
    }
    for (i = 0; i < m->n_rule; i++) {
        m->rule[i].label = rl[i];
        m->rule[i].value = rv[i];
        memset(&m->rule[i].spot, 0, sizeof m->rule[i].spot);
    }
    m->code_label = ui_tr("JOIN CODE");
    m->code = code != NULL && code[0] != '\0' ? code : "------";
    m->copy.label = ui_tr("Copy");
    m->copy.shown = eidos_settings_has_clipboard() != 0;
    m->copy.off = 0;
    m->copy.lit = mp_at(EIDOS_SUI_MP_ACT_COPY, -1);
    m->start.label = ui_tr("Start");
    m->start.shown = m->host && waits;
    m->start.off = block != NULL && block[0] != '\0';
    m->start.lit = mp_at(EIDOS_SUI_MP_ACT_START, -1);
    memset(&m->copy.spot, 0, sizeof m->copy.spot);
    memset(&m->start.spot, 0, sizeof m->start.spot);
    m->leave.label = ui_tr("Leave");
    m->leave.shown = 1;
    m->leave.off = 0;
    m->leave.lit = mp_at(EIDOS_SUI_MP_ACT_LEAVE, -1);
    memset(&m->leave.spot, 0, sizeof m->leave.spot);
    if (!m->host) {
        snprintf(words, sizeof words, ui_trf("Waiting for %s to start."), host_name);
    } else {
        snprintf(words, sizeof words, "%s", m->start.off ? ui_tr(block) : ui_tr("Everyone gets their save from you."));
        words[0] = (char)(words[0] >= 'a' && words[0] <= 'z' ? words[0] - 'a' + 'A' : words[0]);
    }
    m->words = words;
    m->words_wrong = m->host && m->start.off;
    m->notice = notice();
    /* the model's question: it moves the choice and takes the keys itself */
    memset(&m->say, 0, sizeof m->say);
    m->say.words = "";
    to = eidos_sui_lobby_question(&ask, &help, answer);
    if (to != chosen) {
        chosen = to;
        since = in->frame;
    }
    if (to >= 0) {
        snprintf(asked, sizeof asked, "%s\n%s", ask, help);
        m->say.words = asked;
        m->say.ask.n = m->say.ask.total = 2;
        m->say.ask.cur = to;
        m->say.ask.cur_age = in->frame - since;
        m->say.ask.press_age = UI_NEVER;
        m->say.ask.label[0] = answer[0];
        m->say.ask.label[1] = answer[1];
        m->say.ask.longest = "";
        /* a page may set the two answers over each other, the model only knows LEFT and RIGHT */
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN);
        if (eidos_ui_keys_pressed() & (to != 0 ? BW_KEY_UP : BW_KEY_DOWN)) {
            eidos_ui_press(to != 0 ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
        }
    }
    hints_of(&m->hints, to >= 0 ? answer[1] : waits ? ui_tr("Leave") : ui_tr("Close"));
    ui_theme_pages()->lobby(c, m);
    if (to >= 0) {
        for (i = 0; i < 2; i++) {
            if (ui_spot_hit(&m->say.ask.spot[i]) & EIDOS_UI_CLICK) {
                eidos_sui_request_touch(1, i);
            }
        }
        if (eidos_ui_right_click()) {
            eidos_sui_request_touch(1, 1);
        }
        return;
    }
    (void)ui_page_hints_input(&m->hints);
    for (i = 0; !named && i < m->n_rule; i++) {
        mp_spot(&m->rule[i].spot, MP_ROW + rule_at[i], EIDOS_SUI_MP_ROW_VALUE, m->host);
    }
    if (m->copy.shown) {
        mp_spot(&m->copy.spot, EIDOS_SUI_MP_ACT_COPY, 0, 1);
    }
    if (m->start.shown) {
        mp_spot(&m->start.spot, EIDOS_SUI_MP_ACT_START, 0, !m->start.off);
    }
    mp_spot(&m->leave.spot, EIDOS_SUI_MP_ACT_LEAVE, 0, 1);
}

int mp_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int in_game, int shown, int trainer)
{
    const int busy = shown == EIDOS_SUI_MP_BUSY || shown == EIDOS_SUI_MP_JOIN, list = shown == EIDOS_SUI_MP_HOST || shown == EIDOS_SUI_MP_RESTORE;
    const int rows = shown == EIDOS_SUI_MP_MODE || shown == EIDOS_SUI_MP_ROOM || shown == EIDOS_SUI_MP_WORLD;
    const int key = in_game ? 100 : busy || list || rows ? shown : trainer ? 200 : 300;

    if (key == 100 ? !UI_THEME_PAGE(lobby) : busy ? !UI_THEME_PAGE(joining) : list ? !UI_THEME_PAGE(play_list) : rows ? !UI_THEME_PAGE(play_options)
        : trainer ? !UI_THEME_PAGE(look) : !UI_THEME_PAGE(together)) {
        return 0;
    }
    if (key != g_shown || in->frame - g_seen > 2u) {
        g_shown = key;
        g_since = in->frame;
        g_first = 0;
    }
    g_seen = in->frame;
    view->sharp = 1;
    if (in_game) {
        lobby(c, in);
    } else if (busy) {
        joining(c, in, shown);
    } else if (list) {
        play_list(c, in, shown == EIDOS_SUI_MP_RESTORE);
    } else if (rows) {
        options(c, in, shown);
    } else if (trainer) {
        look(c, in);
    } else {
        together(c, in);
    }
    return 1;
}
