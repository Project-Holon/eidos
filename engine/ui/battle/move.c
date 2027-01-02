/*
 * engine/ui/battle/move.c -- the move menu, with the gimmick's button.
 */

#include "battle.h"
#include "mod_state.h"

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param)
    __attribute__((weak));                                    /* 0x0201BD28 */
extern int bw_ui_battle_auto_move(void) __attribute__((weak));
extern int bw_type_effectiveness(u32 atk, u32 def1, u32 def2) __attribute__((weak));
extern const BwModState *bw_mod_state_table(void) __attribute__((weak));

/* sdk/battle_gimmick.c: the gimmick the move screen offers a Pokemon, and the player's choice */
extern u32 bw_gimmick_offer(int pokeId, u32 species, u32 form, u32 item, const u16 *moves, const u8 *types,
                            const u8 *damaging, u32 count, int transformed) __attribute__((weak));
extern void bw_gimmick_ui_set(int pokeId, u32 kind) __attribute__((weak));
extern u32 bw_gimmick_ui(int pokeId) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Move menu                                                           */
/* ------------------------------------------------------------------ */

typedef struct MoveV {
    int id, pp, maxpp, type, category, power, accuracy;
} MoveV;

/* A move's name as the one-screen layout shows it: the spelling later
 * games use where Black and White squeezed it into 12 letters, else the
 * game's own text. */
int bt_move_name(int id, char *out, int cap)
{
    const char *modern;

    if (!msg_line(MSG_MOVE, (u32)id, out, cap)) {
        snprintf(out, (size_t)cap, ui_trf("MOVE %d"), id);
        return 0;
    }
    modern = ui_move_name_modern(id, out);
    if (modern != NULL) {
        snprintf(out, (size_t)cap, "%s", modern);
    }
    return 1;
}

static void move_read(const u8 *poke, int i, MoveV *m)
{
    const u8 *slot = poke + 0x104 + i * 14;
    const u8 *use = slot[12] != 0 ? slot + 6 : slot;

    memset(m, 0, sizeof(*m));
    m->id = (int)rd16(use, 0);
    m->pp = use[2];
    m->maxpp = use[3];
    if (m->id != 0 && WAZA_TOOL_GetParam != NULL) {
        m->type = kit_type((int)WAZA_TOOL_GetParam((u32)m->id, 0));
        m->category = (int)WAZA_TOOL_GetParam((u32)m->id, 2);
        m->power = (int)WAZA_TOOL_GetParam((u32)m->id, 3);
        m->accuracy = ui_move_accuracy((u32)m->id);
    }
}

/*
 * The battle gimmick the Pokemon can use with its move (docs/battle-gimmicks.md,
 * sdk/battle_gimmick.h): ONE control on the move screen, with the gimmick's
 * icon (engine/ui/gimmick_icons.c), where the style has it (theme.h's
 * UI_GIM_*).  A click or a tap, A with the arrows' cursor on it, or R
 * switches it, and the choice goes with the move the player picks next.  A
 * Pokemon never has two gimmicks in the games; where a mod's tables give
 * it more than one kind, each press steps to the next kind and then to off.
 * BtlPokeParam: the species +0x0C, the held item +0x12, the battle id +0x19,
 * Transform bit 5 of +0x1B, the form +0x141.
 */
#define GIM_KINDS 4
#define GIM_ICON  32

static EidosUiRect g_gim_at;        /* the control's place this frame (h 0: none) */
static int g_gim_focus;             /* the arrows' cursor stands on it */

/* Whether the arrows' cursor stands on the control. */
int bt_gimmick_focus(void)
{
    return g_gim_focus;
}

static const char *const gim_names[GIM_KINDS + 1] = { NULL, "Mega Evolution", "Z-Move", "Dynamax", "Terastallize" };

/* What the move screen offers the Pokemon (a bit a kind), and the kind chosen (0: none). */
static u32 gimmick_read(const u8 *poke, const MoveV *mv, u32 *chosen)
{
    u16 moves[4];
    u8 types[4], damaging[4];
    u32 offer;
    int i;

    *chosen = 0;
    if (bw_gimmick_offer == NULL || bw_gimmick_ui_set == NULL || bw_gimmick_ui == NULL) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        moves[i] = (u16)mv[i].id;
        types[i] = (u8)(mv[i].id != 0 && WAZA_TOOL_GetParam != NULL ? WAZA_TOOL_GetParam((u32)mv[i].id, 0) : 0);
        damaging[i] = (u8)(mv[i].category != 0);
    }
    offer = bw_gimmick_offer(poke[0x19], rd16(poke, 0x0C), poke[0x141], rd16(poke, 0x12), moves, types, damaging, 4,
                             (poke[0x1B] >> 5) & 1) & ((2u << GIM_KINDS) - 2u);
    *chosen = bw_gimmick_ui(poke[0x19]);
    if (*chosen > GIM_KINDS || !(offer & (1u << *chosen))) {
        *chosen = 0;
    }
    if (offer == 0) {
        bw_gimmick_ui_set(poke[0x19], 0);
    }
    return offer;
}

/* A press of the control: off, then each kind offered in turn, then off again. */
static u32 gimmick_next(u32 offer, u32 chosen)
{
    u32 k;

    for (k = chosen + 1; k <= GIM_KINDS; k++) {
        if (offer & (1u << k)) {
            return k;
        }
    }
    return 0;
}

/* The control's place in the style, from the moves' and the Pokemon's plate's. */
static void gimmick_place(const UiBattleLayout *l, const Shell *s, int chooser)
{
    int style = ui_theme_active()->battle_gimmick, i, fi;
    int gx0 = l->move[0].x, gx1 = l->move[0].x + l->move[0].w, gy0 = l->move[0].y, gy1 = gy0 + l->move[0].h;
    const EidosUiRect *p;
    EidosUiRect *r = &g_gim_at;

    for (i = 1; i < 4; i++) {
        gx0 = l->move[i].x < gx0 ? l->move[i].x : gx0;
        gx1 = l->move[i].x + l->move[i].w > gx1 ? l->move[i].x + l->move[i].w : gx1;
        gy0 = l->move[i].y < gy0 ? l->move[i].y : gy0;
        gy1 = l->move[i].y + l->move[i].h > gy1 ? l->move[i].y + l->move[i].h : gy1;
    }
    for (i = 0; i < 2; i++) {
        /* (a rotation battle's tabs at the ends of the moves are part of the sheet) */
        if (g_bt_rot_btn[i].h > 0 && rot_style() == UI_ROT_TABS) {
            gx0 = g_bt_rot_btn[i].x < gx0 ? g_bt_rot_btn[i].x : gx0;
            gx1 = g_bt_rot_btn[i].x + g_bt_rot_btn[i].w > gx1 ? g_bt_rot_btn[i].x + g_bt_rot_btn[i].w : gx1;
        }
    }
    /* the Pokemon's own plate.  The plates stay in the field's order whoever chooses, so in a double or triple
     * battle it is the one at the chooser's place in the view (`chooser`, -1 none); a rotation's is the front
     * one.  UI_GIM_BETWEEN stands beside the lowest plate, the one next to the moves, whoever chooses. */
    fi = l->n_own - 1;
    for (i = 0; chooser >= 0 && i < l->n_own && i < s->n; i++) {
        if (s->own_vp[i] == chooser) {
            fi = i;
        }
    }
    for (i = 0; g_bt_rot && i < l->n_own; i++) {
        if (g_bt_rot_role[i] == 0) {
            fi = i;
        }
    }
    if (style == UI_GIM_BETWEEN) {
        fi = l->n_own - 1;
        for (i = 0; i < l->n_own; i++) {
            if (l->own[i].y > l->own[fi].y) {
                fi = i;
            }
        }
    }
    p = fi >= 0 ? &l->own[fi] : NULL;
    if (style == UI_GIM_PLATE && p != NULL) {
        /* the icon and a margin for a finger, at the plate's inner end */
        int right = p->x + p->w / 2 > l->w / 2;

        r->w = r->h = GIM_ICON + 8;
        r->x = right ? p->x - r->w + 5 : p->x + p->w - 5;      /* (the plate's end leans away from it) */
        r->y = p->y + (p->h - r->h) / 2;
    } else if (style == UI_GIM_BETWEEN && p != NULL) {
        /* the middle of the gap between the plate and the moves, level with the plate */
        int right = p->x + p->w / 2 > l->w / 2;
        int a = right ? gx1 : p->x + p->w, b = right ? p->x : gx0;

        r->w = GIM_ICON + 10;
        r->h = GIM_ICON + 8;
        r->x = (a + b - r->w) / 2;
        r->y = p->y + (p->h - r->h) / 2;
    } else {
        /* at the moves' left, as tall as their sheet; it ends above the message where that runs under it */
        r->w = GIM_ICON + 8;
        r->x = gx0 - 3 - r->w;
        r->y = gy0;
        r->h = gy1 - gy0;
        if (r->x < l->msg.x + l->msg.w && r->y + r->h > l->msg.y - 2 && l->msg.y - 2 - r->y >= GIM_ICON + 4) {
            r->h = l->msg.y - 2 - r->y;
        }
    }
}

/* The control's picture: `on` the gimmick is chosen, `hot` the pointer or the arrows' cursor is on it. */
static void gimmick_draw(EidosUiCtx *c, u32 kind, int on, int hot)
{
    const UiThemeOps *t = ui_theme_active();
    const EidosUiRect *r = &g_gim_at;
    const UiImage *im = ui_gimmick_icon(kind, on);
    u32 accent = ui_gimmick_accent(kind);
    int lift = 0;

    if (im == NULL) {
        return;
    }
    if (t->battle_gimmick == UI_GIM_PLATE) {
        /* the icon alone: under the pointer or the cursor it stands a pixel higher over a short line */
        lift = hot ? 1 : 0;
        if (hot) {
            ui_fill(c, r->x + (r->w - 20) / 2, r->y + r->h - 3, 20, 2, on ? accent : UI_WHITE, 255);
        }
    } else if (t->battle_button != NULL) {
        lift = t->battle_button(c, r->x, r->y, r->w, r->h, hot);
        if (on) {
            ui_fill(c, r->x + 4, r->y + r->h - 5 - lift, r->w - 8, 2, accent, 255);
        }
    } else {
        /* Kosmos: a sheet's tile, edged in the gimmick's colour while on and in white under the cursor */
        lift = hot ? 1 : 0;
        ui_panel(c, r->x, r->y - lift, r->w, r->h, UI_CUT_TL | UI_CUT_BR, 5, hot ? UI_BODY2 : UI_BODY,
                 hot ? UI_WHITE : on ? accent : UI_EDGE, 240);
        if (on) {
            ui_fill(c, r->x + 4, r->y + r->h - 5 - lift, r->w - 12, 2, accent, 255);
        }
    }
    ui_image(c, r->x + (r->w - im->w) / 2, r->y + (r->h - im->h) / 2 - lift, im, 1);
}

/*
 * The control in the two-screen layouts, where the game draws its own move
 * menu and this interface does not run (engine/boot/ paints the icon on
 * the lower screen and reads R and the stylus).  Returns 1 while the game's
 * move menu is up for a Pokemon that can use a gimmick: the kind the control
 * shows, whether it is on, and the battle's rule (0 single, 1 double,
 * 2 triple, 3 rotation: a triple's Shift button and a rotation's rotate
 * buttons take the lower left corner).  `press`: the control was pressed,
 * and its next state is taken first.
 */
int eidos_ui_ds_gimmick(int press, u32 *kind, int *on, int *rule)
{
    Bt b;
    u8 *poke;
    MoveV mv[4];
    u32 offer, chosen;
    int i;

    if (!bt_read(&b) || b.in == NULL || (b.screen != 2 && b.screen != 5)) {
        return 0;
    }
    if (b.screen == 5) {
        int slot = (int)((rd32(b.in, 0x68) >> 19) & 3u);

        poke = slot < 3 ? rdp(b.in, 0x2A4 + (u32)slot * 4u) : NULL;
    } else {
        poke = rdp(b.core, 0xBC);
    }
    if (!gptr_ok(poke) || rd32(b.in, 0x220) == 1) {
        return 0;       /* (no Pokemon, or it can only Struggle) */
    }
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &mv[i]);
    }
    offer = gimmick_read(poke, mv, &chosen);
    if (offer == 0) {
        return 0;
    }
    if (press) {
        chosen = gimmick_next(offer, chosen);
        bw_gimmick_ui_set(poke[0x19], chosen);
    }
    *kind = chosen != 0 ? chosen : gimmick_next(offer, 0);
    *on = chosen != 0;
    *rule = b.screen == 5 ? 3 : b.rule;
    return 1;
}

/* A triple battle's Pokemon at the side can change places with the one in
 * the middle, as its turn (BTLV_SCD_WaitMoveTouchStep: rule 2, not the
 * middle's view position 4).  This screen has no tile for it; with speech on
 * SELECT does it. */
int bt_can_shift(const Bt *b)
{
    return (ACC_ASK(acc_on) || UI_THEME_PAGE(battle)) && b->screen == 2 && b->rule == 2 && bt_chooser_vp(b) != 4;
}

static int move_match(void)
{
    Bt b;

    /* 2 the move screen; 5 a rotation battle's, with its rotate buttons */
    return bt_read(&b) && b.in != NULL && (b.screen == 2 || b.screen == 5);
}

/*
 * A finger on the move tiles: the move under it shows its details, and stays
 * shown after it lifts.  Lifted on the tile it went down on it takes the move;
 * one that slid to another tile was only reading, and takes none.
 */
typedef struct MoveTouch {
    int on;                         /* the pointer is a finger              */
    int shown, taken;               /* tiles, -1 none                       */
} MoveTouch;

static MoveTouch move_touch(const UiBattleLayout *l, const MoveV *mv, u32 frame, int slot)
{
    static int start = -1, slid, shown = -1, last_slot;
    static u32 seen;
    MoveTouch t = { eidos_ui_is_touch(), -1, -1 };
    int x = -1, y = -1, px, py, pressed, released, held, i, over = -1;

    if (!t.on || frame - seen > 10u || slot != last_slot) {
        start = shown = -1;
        slid = 0;
    }
    seen = frame;
    last_slot = slot;
    if (!t.on) {
        return t;
    }
    held = eidos_ui_pointer(&px, &py, &pressed, &released);
    (void)eidos_ui_mouse_pos(&x, &y);
    for (i = 0; i < 4 && x >= 0; i++) {
        const EidosUiRect *r = &l->move[i];

        if (mv[i].id != 0 && x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) {
            over = i;
        }
    }
    if (pressed) {
        start = over;
        slid = 0;
    }
    if ((held || released) && over >= 0) {
        shown = over;
    }
    if (over != start) {
        slid = 1;
    }
    if (released) {
        t.taken = start >= 0 && !slid ? over : -1;
        start = -1;
    }
    t.shown = shown;
    return t;
}

static const int tap_x[5] = { 64, 191, 64, 191, 215 };
static const int tap_y[5] = { 56, 56, 104, 104, 167 };

/* What a theme's page tells of a move (theme_battle.h). */
void bt_page_move_info(UiBattleInfo *info, int id, int type, int category, int power, int accuracy, int pp, int maxpp)
{
    const char *d = ui_game_text(2, MSG_MOVE_DESC, (u32)id);
    char name[40], about[300];
    int n = 0;

    bt_move_name(id, name, sizeof name);
    for (; d != NULL && *d != '\0' && n < (int)sizeof about - 1; d++) {
        about[n++] = *d == '\n' ? ' ' : *d;
    }
    about[n] = '\0';
    info->name = bt_page_keep(name);
    info->about = bt_page_keep(about);
    info->type = type;
    info->category = category == 2 ? 1 : category == 1 ? 0 : 2;
    info->power = power > 1 ? power : UI_NO_VALUE;
    info->accuracy = accuracy > 0 && accuracy <= 100 ? accuracy : UI_NO_VALUE;
    info->pp = pp;
    info->maxpp = maxpp;
}

/* The gimmick's button of a theme's page: R, a tap.  Returns the kind chosen. */
static void page_gimmick(UiBattle *m, const UiBattle *was, const u8 *poke, const MoveV *mv)
{
    u32 chosen;
    const u32 offer = gimmick_read(poke, mv, &chosen);
    const int st = ui_spot_hit(&was->gimmick.spot);

    if (offer == 0) {
        return;
    }
    eidos_ui_take_keys(BW_KEY_R);
    if ((st & EIDOS_UI_CLICK) || (eidos_ui_keys_pressed() & BW_KEY_R)) {
        chosen = gimmick_next(offer, chosen);
        bw_gimmick_ui_set(poke[0x19], chosen);
    }
    m->gimmick.kind = (int)(chosen != 0 ? chosen : gimmick_next(offer, 0));
    m->gimmick.name = ui_tr(gim_names[m->gimmick.kind]);
    m->gimmick.on = chosen != 0;
    m->gimmick.hover = (st & EIDOS_UI_HOVER) != 0;
    m->gimmick.icon = ui_gimmick_icon((u32)m->gimmick.kind, chosen != 0);
    m->gimmick.accent = ui_gimmick_accent((u32)m->gimmick.kind);
}

/* A rotation battle: the two that wait are buttons, left and right turn too. */
static void page_rotate(UiBattle *m, const UiBattle *was, const Bt *b, u32 frame)
{
    const u32 k = eidos_ui_keys_pressed();
    int i, j;

    for (i = 0; i < m->n_mine; i++) {
        const int turn = m->mine[i].turn, e = turn == 2 ? 0 : 1;        /* the game's entry 5 turns left, 6 right */
        int st = 0;

        for (j = 0; j < was->n_mine; j++) {
            st |= was->mine[j].turn == turn ? ui_spot_hit(&was->mine[j].spot) : 0;
        }
        if (turn == 0 || !bt_entry_on(b, 5 + e)) {
            continue;
        }
        m->mine[i].hover = (st & EIDOS_UI_HOVER) != 0;
        if ((st & EIDOS_UI_CLICK) || (k & (e == 0 ? BW_KEY_LEFT : BW_KEY_RIGHT))) {
            bt_tap_request(e == 0 ? 40 : 120, 172, bt_sig(b, 2), frame);
        }
    }
}

/* The moves for a theme that draws the battle whole. */
static void move_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b)
{
    UiBattle *m = bt_page_begin(c, in, b, UI_BTL_MOVES);
    const UiBattle *was = bt_page_was();
    const int rot = b->screen == 5, struggle = rd32(b->in, 0x220) == 1;
    const int slot = rot ? (int)((rd32(b->in, 0x68) >> 19) & 3u) : 0;
    const u8 *poke = rot ? (slot < 3 ? rdp(b->in, 0x2A4 + (u32)slot * 4u) : NULL) : rdp(b->core, 0xBC);
    int i, cur, to, hovered = -1, en[4];
    EidosUiRect at[4];
    UiBattleLayout l;
    MoveTouch touch;
    MoveV mv[4];

    if (!gptr_ok(poke)) {
        return;
    }
    keys_live(b);
    cur = bt_input_cursor(b);
    bt_note_key_choice(b, cur);
    memset(&l, 0, sizeof l);
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &mv[i]);
        l.move[i] = at[i] = bt_page_box(&was->row[i].spot);
    }
    if (!struggle) {
        page_gimmick(m, was, poke, mv);
    }
    if (rot) {
        page_rotate(m, was, b, in->frame);
    }
    touch = move_touch(&l, mv, in->frame, slot);
    m->n_row = struggle ? 1 : 4;
    for (i = 0; i < m->n_row; i++) {
        const int st = ui_spot_hit(&was->row[i].spot);
        const int usable = struggle || (mv[i].id != 0 && mv[i].pp != 0 && bt_entry_on(b, i));
        char name[40], pp[16];

        en[i] = struggle || (mv[i].id != 0 && bt_entry_on(b, i));
        m->row[i].words = m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].empty = !struggle && mv[i].id == 0;
        if (touch.on && !struggle ? touch.shown == i : (st & EIDOS_UI_HOVER) != 0) {
            hovered = i;
        }
        if ((touch.on && !struggle ? touch.taken == i : (st & EIDOS_UI_CLICK) != 0) && usable) {
            bt_tap_request(struggle ? 128 : tap_x[i], struggle ? 80 : tap_y[i], bt_sig(b, 2), in->frame);
            bt_note_click(b, i);
            cur = i;
        }
        if (struggle) {
            m->row[i].words = ui_tr("Struggle");
            m->row[i].type = 0;
        } else if (mv[i].id != 0) {
            const char *eff = NULL;

            if (eidos_settings_get(EIDOS_OPT_MOVE_EFFECT) != 0 && m->n_foe == 1 && mv[i].category != 0
                && WAZA_TOOL_GetParam != NULL && bw_type_effectiveness != NULL && bw_mod_state_table != NULL) {
                const BwModState *mst = bw_mod_state_table();
                BwMonRef foe;
                u32 t1 = 0, t2 = 0;

                if (mst != NULL && mst->battle_ref != NULL && mst->battle_get != NULL
                    && mst->battle_ref(1u, 0u, &foe) == 0
                    && mst->battle_get(foe, BW_MON_FIELD_TYPE1, &t1) == 0
                    && mst->battle_get(foe, BW_MON_FIELD_TYPE2, &t2) == 0) {
                    int mult = bw_type_effectiveness(WAZA_TOOL_GetParam((u32)mv[i].id, 0), t1, t2);

                    if (mult == 0)       eff = "0x";
                    else if (mult == 1)  eff = "1/4";
                    else if (mult == 2)  eff = "1/2";
                    else if (mult == 8)  eff = "2x";
                    else if (mult >= 16) eff = "4x";
                }
            }
            bt_move_name(mv[i].id, name, sizeof name);
            if (eff != NULL) {
                snprintf(pp, sizeof pp, "%s %d/%d", eff, mv[i].pp, mv[i].maxpp);
            } else {
                snprintf(pp, sizeof pp, "%d/%d", mv[i].pp, mv[i].maxpp);
            }
            m->row[i].words = bt_page_keep(name);
            m->row[i].right = bt_page_keep(pp);
            m->row[i].type = mv[i].type;
            m->row[i].off = !usable;
        }
    }
    to = bt_page_step(at, en, m->n_row, cur);
    if (to >= 0) {
        bt_set_input_cursor(b, to);
        cur = to;
    }
    if (g_bt_click_cur < 0 && hovered >= 0 && (touch.on || !eidos_ui_keys_lit())) {
        cur = hovered;
    }
    if (cur < 0 || cur >= m->n_row || m->row[cur].empty) {
        cur = 0;
    }
    bt_page_cursor(m, cur, g_bt_click_cur >= 0);
    bt_page_moves_of(m, slot);
    if (!struggle) {
        bt_page_move_info(&m->info, mv[cur].id, mv[cur].type, mv[cur].category, mv[cur].power, mv[cur].accuracy,
                          mv[cur].pp, mv[cur].maxpp);
    }
    if (bt_can_shift(b)) {
        eidos_ui_take_keys(BW_KEY_SELECT);
        if (eidos_ui_keys_pressed() & BW_KEY_SELECT) {
            bt_tap_request(40, 167, bt_sig(b, 2), in->frame);
        }
    }
    bt_tap_service(bt_sig(b, 2), in->frame);
    m->can_back = 1;
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    m->say.letters = NULL;
    bt_page_hint(m, "A", "Use");
    bt_page_hint(m, "B", "Back");
    if (m->gimmick.kind != 0) {
        bt_page_hint(m, "R", gim_names[m->gimmick.kind]);
    }
    if (bt_can_shift(b)) {
        bt_page_hint(m, "SELECT", "Shift");
    }
    if (rot) {
        bt_page_hint(m, "Left Right", "Rotate");
    }
    bt_page_hint(m, rot ? "Up Down" : "Arrows", "Move");
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
}

/* The tile width at which the longest of the four names fits in the medium font. */
static int move_names_w(const MoveV *mv)
{
    int i, most = 0;

    for (i = 0; i < 4; i++) {
        char name[40];
        int w;

        if (mv[i].id != 0) {
            bt_move_name(mv[i].id, name, sizeof(name));
            w = ui_text_w(name, UI_FONT_MEDIUM) + MOVE_TILE_PAD;
            most = w > most ? w : most;
        }
    }
    return most;
}

static void move_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    u32 keys[4] = { BW_KEY_A, BW_KEY_B, 0, 0 };
    static u32 gim_seen;        /* the last frame the gimmick control was up */
    Bt b;
    Shell sh;
    UiBattleLayout l;
    const UiThemeOps *theme = ui_theme_active();
    const char *hints[8] = { "A", "Use", "B", "Back" };
    int nhints = 2;
    int i, hovered = -1, cur, struggle, th, x0, info_y, rot, rot_slot = 0, gim_hot = 0;
    u32 gim_offer = 0, gim_chosen = 0;
    u8 *poke;
    MoveV mv[4];
    char prompt_buf[96];

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->hide_2d = 1;
    (void)bt_held_view(view);
    view->mode = EIDOS_VIEW_WORLD;
    if (UI_THEME_PAGE(battle)) {
        if (bt_refusal_now(&b)) {
            bt_say_page(c, view, in, &b);
            return;
        }
        move_page(c, view, in, &b);
        return;
    }
    if (bt_refusal_now(&b)) {
        bt_refusal_draw(c, &b);
        return;
    }
    bt_shell_layout(c, &b, &sh);
    rot = b.screen == 5;
    if (rot) {
        /* a rotation battle's move screen (input screen 5): the moves of
         * the Pokemon the rotation buttons show, BtlvInput.pokeParam
         * [flags.slotIndex] (+0x2A4; slotIndex is bits 19-20 of +0x68) */
        rot_slot = (int)((rd32(b.in, 0x68) >> 19) & 3u);
        poke = rot_slot < 3 ? rdp(b.in, 0x2A4 + (u32)rot_slot * 4u) : NULL;
    } else {
        poke = rdp(b.core, 0xBC);
    }
    if (!gptr_ok(poke)) {
        return;
    }
    struggle = rd32(b.in, 0x220) == 1;
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &mv[i]);
    }
    sh.move_w = struggle ? 0 : move_names_w(mv);
    bt_battle_begin(c, &sh, &l, UI_BATTLE_MOVES);
    bt_chooser_corners(c, &b);
    keys_live(&b);
    cur = bt_input_cursor(&b);
    /* the gimmick control: there while the Pokemon can use one with a move */
    g_gim_at.h = 0;
    if (!struggle) {
        gim_offer = gimmick_read(poke, mv, &gim_chosen);
    }
    if (gim_offer != 0) {
        int st;

        gimmick_place(&l, &sh, b.rule == 1 || b.rule == 2 ? bt_chooser_vp(&b) : -1);
        if (in->frame - gim_seen > 2u) {
            g_gim_focus = 0;        /* (the screen just opened: the cursor is the game's, on a move) */
        }
        gim_seen = in->frame;
        /* R anywhere, A with the cursor on it (both kept from the game), a click or a tap */
        eidos_ui_take_keys(BW_KEY_R | (g_gim_focus ? BW_KEY_A : 0));
        st = hit(c, g_gim_at.x, g_gim_at.y, g_gim_at.w, g_gim_at.h);
        gim_hot = (st & EIDOS_UI_HOVER) != 0;
        if ((st & EIDOS_UI_CLICK) || (eidos_ui_keys_pressed() & BW_KEY_R)
            || (g_gim_focus && (eidos_ui_keys_pressed() & BW_KEY_A))) {
            gim_chosen = gimmick_next(gim_offer, gim_chosen);
            bw_gimmick_ui_set(poke[0x19], gim_chosen);
        }
    } else {
        g_gim_focus = 0;
    }
    if (!g_gim_focus) {
        bt_note_key_choice(&b, cur);
    }
    th = l.move[0].h;
    x0 = l.move[0].x;
    info_y = l.info_y;
    if (struggle) {
        /* one tile across the last row (Kosmos: the plates' width) */
        int sw = theme->battle_layout != NULL ? l.move[3].x + l.move[3].w - l.move[2].x : sh.pw;
        int st = hit(c, l.move[2].x, l.move[2].y, sw, th);

        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(128, 80, bt_sig(&b, 2), in->frame);
        }
        if (theme->battle_move != NULL) {
            theme->battle_move(c, l.move[2].x, l.move[2].y, sw, th, 0, ui_tr("Struggle"), 1, 1, 1, 1);
        } else {
            bt_move_tile(c, l.move[2].x, l.move[2].y - 1, sw, th, 0, ui_tr("Struggle"), 1, 1, 1, 1);
        }
    } else {
        int en[4], mv_clipped = 0;
        EidosUiRect mv_clip;
        const MoveTouch touch = move_touch(&l, mv, in->frame, rot_slot);

        for (i = 0; i < 4; i++) {
            int usable = mv[i].id != 0 && mv[i].pp != 0 && b.in[0x25A + i] != 0;
            int st = hit(c, l.move[i].x, l.move[i].y, l.move[i].w, l.move[i].h);

            en[i] = mv[i].id != 0 && b.in[0x25A + i] != 0;
            if (touch.on ? touch.shown == i : (st & EIDOS_UI_HOVER) != 0) {
                hovered = i;
            }
            if ((touch.on ? touch.taken == i : (st & EIDOS_UI_CLICK) != 0) && usable) {
                bt_tap_request(tap_x[i], tap_y[i], bt_sig(&b, 2), in->frame);
                bt_note_click(&b, i);
                cur = i;
            }
        }
        if (bw_ui_battle_auto_move != NULL && bw_ui_battle_auto_move() != 0) {
            int want = bw_ui_battle_auto_move(), k = 0, j, t = auto_tick(2, in->frame);

            eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);

            for (i = 0; i < 4; i++) {
                if (mv[i].id == want) {
                    k = i;
                }
            }
            /* a step every 30 frames up to the move, 130 frames on it */
            for (j = 0; j <= k; j++) {
                if (t == 30 * j && en[j]) {
                    bt_set_input_cursor(&b, j);
                    cur = j;
                }
            }
            if (t >= 30 * k + 130 && (t - (30 * k + 130)) % 60 == 0) {
                bt_tap_request(tap_x[k], tap_y[k], bt_sig(&b, 2), in->frame);
                bt_note_click(&b, k);
                cur = k;
            }
        }
        {
            int to;

            if (rot || g_gim_at.h > 0) {
                /* a rotation battle: the arrows go among the four moves and the two rotate buttons (the game's
                 * entries 5 and 6; its own d-pad reaches them, ov094 d_0220AEA4), each to the nearest entry that
                 * way where this screen draws them (#75: the arrows never left the moves).  The gimmick control
                 * is one more stop (entry 7, the interface's own: the game's cursor stays on its move) */
                EidosUiRect at[8];
                int on[8], k2, from;

                memset(at, 0, sizeof at);
                for (k2 = 0; k2 < 4; k2++) {
                    at[k2] = l.move[k2];
                    on[k2] = en[k2];
                }
                on[4] = 0;
                for (k2 = 0; k2 < 2; k2++) {
                    at[5 + k2] = g_bt_rot_btn[k2];
                    on[5 + k2] = rot && b.in[0x25A + 5 + k2] != 0 && g_bt_rot_btn[k2].h > 0;
                }
                at[7] = g_gim_at;
                on[7] = g_gim_at.h > 0;
                from = g_gim_focus && on[7] ? 7 : cur >= 0 && cur < 7 && on[cur] ? cur : 0;
                to = bt_near_step(on, from, at, 8);
                if (to == 7) {
                    g_gim_focus = 1;
                    eidos_ui_take_keys(BW_KEY_A);
                    to = -1;
                } else if (to >= 0) {
                    g_gim_focus = 0;
                }
            } else {
                to = bt_grid_step(en, cur, theme->battle_layout != NULL ? l.move : NULL);
            }
            if (to >= 0) {
                bt_set_input_cursor(&b, to);
                cur = to;
            }
        }
        {
            /* a rotation's other Pokemon's moves (a rotate button): the new
             * tiles rise into place one after another inside the moves' area
             * (bt_mv_rise) instead of the old ones changing at once */
            static int mv_slot = -1;
            static u32 mv_start, mv_last;
            u32 fl = 0;
            int slot_now;

            memcpy(&fl, b.in + 0x68, 4);
            slot_now = rot ? (int)((fl >> 19) & 3u) : -1;
            if (in->frame - mv_last > 2u) {
                mv_slot = slot_now;             /* (the screen just opened: no rise) */
                mv_start = in->frame - 60u;
            } else if (slot_now != mv_slot) {
                mv_slot = slot_now;
                mv_start = in->frame;
            }
            mv_last = in->frame;
            g_bt_mv_rise_t = (int)(in->frame - mv_start);
        }
        if (g_bt_mv_rise_t < MV_RISE_FRAMES + 6) {
            int x0c = l.move[0].x, y0c = l.move[0].y, x1c = x0c, y1c = y0c;

            for (i = 0; i < 4; i++) {
                x0c = l.move[i].x < x0c ? l.move[i].x : x0c;
                y0c = l.move[i].y < y0c ? l.move[i].y : y0c;
                x1c = l.move[i].x + l.move[i].w > x1c ? l.move[i].x + l.move[i].w : x1c;
                y1c = l.move[i].y + l.move[i].h > y1c ? l.move[i].y + l.move[i].h : y1c;
            }
            ui_push(c, 0, 0, &mv_clip);
            ui_clip(c, x0c - 4, y0c - 2, x1c - x0c + 8, y1c - y0c + 4);
            mv_clipped = 1;
        }
        for (i = 0; i < 4; i++) {
            char name[40];
            int sel = g_bt_click_cur < 0 && hovered >= 0 ? hovered == i : cur == i && !g_gim_focus;
            int x = l.move[i].x, y = l.move[i].y + bt_mv_rise(i, l.move[i].h), tw = l.move[i].w, mh = l.move[i].h;

            if (mv[i].id == 0) {
                if (theme->battle_move != NULL) {
                    theme->battle_move(c, x, y, tw, mh, -1, NULL, 0, 0, 0, 0);
                } else {
                    ui_panel(c, x, y, tw, mh, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 160);
                }
                continue;
            }
            bt_move_name(mv[i].id, name, sizeof(name));
            if (theme->battle_move != NULL) {
                theme->battle_move(c, x, y, tw, mh, mv[i].type, name, mv[i].pp, mv[i].maxpp, sel,
                                   mv[i].pp != 0 && en[i]);
            } else {
                bt_move_tile(c, x, y - (sel ? 1 : 0), tw, mh, mv[i].type, name, mv[i].pp,
                          mv[i].maxpp, sel, mv[i].pp != 0 && en[i]);
            }
        }
        if (mv_clipped) {
            ui_pop(c, 0, 0, &mv_clip);
            mv_clipped = 0;
        }
        {
            int shown = hovered >= 0 ? hovered : (cur >= 0 && cur < 4 ? cur : 0);

            if (mv[shown].id != 0 && theme->battle_move_info != NULL) {
                char name[40], desc[256];
                const char *d = ui_game_text(2, 202, (u32)mv[shown].id);
                UiMoveInfo mi;
                int n = 0;

                bt_move_name(mv[shown].id, name, sizeof(name));
                /* the description on one line */
                for (; d != NULL && *d != '\0' && n < (int)sizeof(desc) - 1; d++) {
                    desc[n++] = *d == '\n' ? ' ' : *d;
                }
                desc[n] = '\0';
                mi.name = name;
                mi.desc = desc;
                mi.type = mv[shown].type;
                mi.category = mv[shown].category == 2 ? 1 : mv[shown].category == 1 ? 0 : 2;
                mi.power = mv[shown].power;
                mi.accuracy = mv[shown].accuracy;
                mi.pp = mv[shown].pp;
                mi.maxpp = mv[shown].maxpp;
                theme->battle_move_info(c, &l, &mi);
            } else if (mv[shown].id != 0) {
                char info[48];

                ui_category_icon(c, x0 + 2, info_y,
                                 mv[shown].category == 2 ? 1 : mv[shown].category == 1 ? 0 : 2);
                snprintf(info, sizeof(info), ui_trf("PWR %d  ACC %d"), mv[shown].power, mv[shown].accuracy);
                if (mv[shown].accuracy == 0) {          /* it cannot miss */
                    snprintf(info, sizeof(info), mv[shown].power != 0 ? ui_trf("PWR %d") : "", mv[shown].power);
                } else if (mv[shown].power == 0) {
                    snprintf(info, sizeof(info), ui_trf("ACC %d"), mv[shown].accuracy);
                }
                ui_text(c, x0 + 22, info_y + ui_text_y(11, UI_FONT_SMALL), info, UI_LIGHT, UI_EDGE,
                        UI_FONT_SMALL, 1);
            }
        }
    }
    if (rot) {
        /* the game's two rotate buttons (sBtlvInputSectionData.da entries 5
         * and 6: x 0-80 and 80-160, y 152-192 on its screen) where the style
         * has them (bt_rot_place); lit under the pointer or the game's cursor
         * (#75: the keys reach them too).  A press turns the player's
         * Pokemon (sdk/battle_view.c), and the plates follow the order they
         * stand in (bt_rot_order) */
        int k;

        g_bt_rot_scr = eidos_ui_screen(in, 1);
        for (k = 0; k < 2; k++) {
            const EidosUiRect *r = &g_bt_rot_btn[k];
            int st;

            if (r->h == 0) {
                continue;
            }
            st = hit(c, r->x, r->y, r->w, r->h);
            g_bt_rot_hot[k] = (st & EIDOS_UI_HOVER) != 0 || (hovered < 0 && cur == 5 + k);
            if (rot_style() == UI_ROT_TABS) {
                int s = r->w - 6 < ROT_RING ? r->w - 6 : ROT_RING;
                int lift = rot_button_face(c, r, g_bt_rot_hot[k]);

                bt_rot_ring(c, g_bt_rot_scr, k, r->x + (r->w - s) / 2, r->y + (r->h - s) / 2 - lift, s, 255);
            }
            if ((st & EIDOS_UI_CLICK) && b.in[0x25A + 5 + k] != 0) {
                bt_tap_request(k == 0 ? 40 : 120, 172, bt_sig(&b, 2), in->frame);
            }
        }
    }
    if (bt_can_shift(&b)) {
        /* the DS's Shift button (region 5 of gBtlvScdMoveRegionsDoubleA) */
        eidos_ui_take_keys(BW_KEY_SELECT);
        if (eidos_ui_keys_pressed() & BW_KEY_SELECT) {
            bt_tap_request(40, 167, bt_sig(&b, 2), in->frame);
        }
    }
    bt_tap_service(bt_sig(&b, 2), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_prompt_choosing(&b, prompt_buf, sizeof(prompt_buf));
    /* a theme that shows the move's facts in the message's place shows no prompt */
    bt_shell_draw(c, &b, &sh, theme->battle_move_info != NULL && !struggle ? NULL : prompt_buf, 0);
    if (g_gim_at.h > 0) {
        u32 kind = gim_chosen != 0 ? gim_chosen : gimmick_next(gim_offer, 0);

        gimmick_draw(c, kind, gim_chosen != 0, gim_hot || (g_gim_focus && eidos_ui_keys_lit()));
        hints[2 * nhints] = "R";
        hints[2 * nhints + 1] = gim_names[kind];
        keys[nhints++] = BW_KEY_R;
    }
    if (bt_can_shift(&b)) {
        hints[2 * nhints] = "SELECT";
        hints[2 * nhints + 1] = "Shift";
        keys[nhints++] = BW_KEY_SELECT;
    }
    bt_draw_hint_strip(c, 0, c->canvas->w, hints, nhints, keys);
}

const EidosUiRecipe bt_recipe_move = { "battle_move", move_match, move_run, NULL, 0 };
