/*
 * engine/ui/party/forget.c -- choosing the move to forget.
 */

#include "party.h"

extern u32   WAZA_TOOL_GetParam(u32 move, u32 param) BW_WEAK;
extern u32 bw_ui_forget_refusal(u32 *serial) BW_WEAK;

int g_party_forget_next = -1;  /* a move to pick once the picked one is put back */
int g_party_forget_refused = -1;   /* the slot whose refusal shows in the description's place; -1 none */
u32 g_party_forget_refusal_seen;   /* the refusals counted so far */
int g_party_forget_steps;      /* cursor steps still to press: + down, - up */
int g_party_forget_to = -1;    /* the slot those steps lead to: lit from the press on (-1: none) */
static u32 g_forget_step_frame;

/* The slot an arrow leads to on the page: 0 1 / 2 3 / the new move, 4. */
static int forget_target(int cur, u32 keys, int column)
{
    if (column) return (keys & BW_KEY_UP) ? (cur + 4) % 5 : (keys & BW_KEY_DOWN) ? (cur + 1) % 5 : cur;
    if (keys & BW_KEY_LEFT) return cur < 4 ? cur ^ 1 : cur;
    if (keys & BW_KEY_RIGHT) return cur < 4 ? cur ^ 1 : cur;
    if (keys & BW_KEY_UP) return cur == 4 ? 2 : cur >= 2 ? cur - 2 : 4;
    if (keys & BW_KEY_DOWN) return cur == 4 ? 0 : cur + 2 > 4 ? 4 : cur + 2;
    return cur;
}

int party_move_pp(u32 mv)
{
    return mv != 0 && WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam(mv, 5) : 0;
}

/* What the arrows do on the page, and what is still to press for them. */
void party_forget_keys(const SummaryView *s, u32 in_frame, PartyForget *f)
{
    const void *sk = rdp(s->work, SW_SKILL);
    int picking = sk != NULL && rds32(sk, SK_PICKING) != 0;
    int held = sk != NULL ? (int)rd8(sk, SK_HELD) : 5;
    int busy = sk == NULL || rds32(sk, SK_CONFIRMED) != 0 || s->seq != 4;

    if (held > 3) {
        picking = 0;
    }
    /* the game refused the move under its cursor: its sentence shows where
     * the description is, until another move is looked at */
    if (bw_ui_forget_refusal != NULL) {
        u32 serial = 0;
        u32 result = bw_ui_forget_refusal(&serial);

        if (serial != g_party_forget_refusal_seen) {
            g_party_forget_refusal_seen = serial;
            /* (the game prints its text for result 1 only) */
            g_party_forget_refused = result == 1 && s->cursor < 4 ? s->cursor : -1;
        }
    }
    if (picking || busy) {
        g_party_forget_refused = -1;
    }
    if (!picking && !busy) {
        u32 keys;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        keys = eidos_ui_keys_pressed() & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (keys != 0 && g_party_forget_steps == 0 && s->cursor <= 4) {
            int to = forget_target(s->cursor, keys, f->column), d = to - s->cursor;

            /* the game's column wraps through five slots: the shorter way */
            if (d > 2) d -= 5;
            if (d < -2) d += 5;
            g_party_forget_steps = d;
            g_party_forget_to = d != 0 ? to : -1;
        }
        /* one press every other frame, so the game sees each as new */
        if (g_party_forget_steps != 0 && in_frame - g_forget_step_frame >= 2) {
            eidos_ui_press(g_party_forget_steps > 0 ? BW_KEY_DOWN : BW_KEY_UP, 1);
            g_party_forget_steps += g_party_forget_steps > 0 ? -1 : 1;
            g_forget_step_frame = in_frame;
        }
    } else {
        g_party_forget_steps = 0;
    }
    if (g_party_forget_to == s->cursor || (g_party_forget_steps == 0 && in_frame - g_forget_step_frame > 8)) {
        g_party_forget_to = -1;           /* the game's cursor is there (or the steps were dropped) */
    }
    /* a move clicked while another was picked: once that one is back */
    if (g_party_forget_next >= 0 && !picking && !busy) {
        eidos_ui_tap(76, k_party_slot_tap_y[g_party_forget_next], 3);
        g_party_forget_next = -1;
    }
    f->picking = picking;
    f->held = held;
    f->busy = busy;
}

/* A click on one of the five moves. */
void party_forget_click(const PartyForget *f, int slot)
{
    if (slot == 4) {
        if (f->picking) {
            eidos_ui_press(BW_KEY_B, 3);        /* the new move stays: back */
        }
    } else if (!f->picking) {
        eidos_ui_tap(76, k_party_slot_tap_y[slot], 3);
    } else if (slot != f->held) {
        eidos_ui_press(BW_KEY_B, 3);
        g_party_forget_next = slot;
    }
}

void party_forget_view(EidosUiCtx *c, const SummaryView *s, int mx, int my, int mw, int mh,
                        u32 in_frame)
{
    PartyForget f = { 0 };
    int picking, held, busy;
    int ix = mx + 8, iy = my + 4 + 22 + 6, iw = mw - 16;
    int nav_y = my + mh - 6 - 18, i, hov = -1, shown, st;
    int mw2 = (iw - 24) / 2;
    u32 newmove = rd16(s->param, SP_NEWMOVE);
    char nick[40], q[48];
    static const char *const hints_pick[] = { "A", "Forget", "B", "Back" };
    static const char *const hints_list[] = { "A", "Choose", "B", "Give up" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };

    party_forget_keys(s, in_frame, &f);
    picking = f.picking;
    held = f.held;
    busy = f.busy;
    ui_panel(c, ix, iy, iw, nav_y - iy - 4, UI_CUT_TL | UI_CUT_BR, 5, UI_NAVY, 0x084A73u, 245);
    {
        const UiImage *icon = ui_mon_icon((u16)pv(s->mon, P_SPECIES), (u8)pv(s->mon, P_FORM), (int)pv(s->mon, P_GENDER), 0);
        u32 hp = pv(s->mon, P_HP), maxhp = pv(s->mon, P_MAXHP);
        int nx;

        if (icon != NULL) {
            ui_image(c, ix + 8, iy + 6, icon, 1);
        }
        mon_nick(s->mon, nick, (int)sizeof nick);
        nx = ui_text(c, ix + 38, iy + 6, nick, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_gender(c, nx + 3, iy + 6, gender_of(s->mon), UI_FONT_LARGE);
        snprintf(q, sizeof q, "%s%d", ui_tr("Lv."), (int)pv(s->mon, P_LEVEL));
        ui_text(c, ix + iw - 8 - ui_text_w(q, UI_FONT_LARGE), iy + 6, q, UI_LIGHT, UI_EDGE,
                UI_FONT_LARGE, 1);
        ui_bar(c, ix + 38, iy + 24, iw - 100, 4, (int)hp, (int)maxhp);
        snprintf(q, sizeof q, "%u/%u", (unsigned)hp, (unsigned)maxhp);
        ui_text(c, ix + iw - 8 - ui_text_w(q, UI_FONT_SMALL), iy + 20, q, UI_LIGHT, UI_EDGE,
                UI_FONT_SMALL, 1);
    }
    for (i = 0; i < 5; i++) {
        u32 mv = i < 4 ? bv(s->box, P_MOVE1 + (u32)i) : newmove;
        int x2 = i < 4 ? ix + 8 + (i % 2) * (mw2 + 8) : ix + 8 + (iw - 16 - mw2) / 2;
        int y2 = iy + 34 + (i / 2) * 26;
        EidosUiRect r;
        MoveInfo m;
        char name[64];
        int hit, sel;

        if (mv == 0) {
            ui_move_row(c, x2, y2, mw2, 0, NULL, 0, 0, 0);
            continue;
        }
        r.x = x2; r.y = y2; r.w = mw2; r.h = 22;
        hit = busy ? 0 : eidos_ui_hit(r);
        if (hit & EIDOS_UI_HOVER) {
            hov = i;
        }
        if (hit & EIDOS_UI_CLICK) {
            party_forget_click(&f, i);
        }
        party_move_info(mv, &m);
        (void)msg_text(BANK_MOVE, mv, name, (int)sizeof name, 0);
        if (ui_move_name_modern((int)mv, name) != NULL) {
            snprintf(name, sizeof name, "%s", ui_move_name_modern((int)mv, name));
        }
        sel = (picking && i == held) || hov == i ||
              (!picking && (g_party_forget_to >= 0 ? g_party_forget_to : s->cursor) == i && eidos_ui_keys_lit());
        ui_move_row(c, x2, y2, mw2, m.type, name,
                    i < 4 ? (int)bv(s->box, P_PP1 + (u32)i) : party_move_pp(mv),
                    i < 4 ? (int)bv(s->box, P_MAXPP1 + (u32)i) : party_move_pp(mv), sel);
        if (i == 4) {
            ui_text(c, x2 + mw2 + 8, y2 + ui_text_y(22, UI_FONT_SMALL), ui_tr("NEW"), UI_CYAN, UI_NAVY,
                    UI_FONT_SMALL, 1);
        }
    }
    /* the details: the move under the pointer, else the picked one, else
     * the one under the game's cursor */
    shown = hov >= 0 ? hov : picking ? held : g_party_forget_to >= 0 ? g_party_forget_to : (s->cursor < 5 ? s->cursor : 4);
    if (shown != g_party_forget_refused) {
        g_party_forget_refused = -1;
    }
    {
        u32 mv = shown < 4 ? bv(s->box, P_MOVE1 + (u32)shown) : newmove;
        int dy = iy + 34 + 3 * 26, dh = nav_y - 4 - 4 - dy;
        MoveInfo m;
        char lab[24], info[48], d[300];

        if (mv != 0 && dh >= 24) {
            party_move_info(mv, &m);
            ui_panel(c, ix + 8, dy, iw - 16, dh, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
            ui_category_icon(c, ix + 13, dy + 4, kit_class(m.klass));
            (void)msg_text(BANK_SUMMARY, 147, lab, (int)sizeof lab, 0);
            if (m.power > 1) {
                snprintf(info, sizeof info, "%s %d", lab, m.power);
            } else {
                snprintf(info, sizeof info, "%s --", lab);
            }
            ui_text(c, ix + 33, dy + 3 + ui_text_y(11, UI_FONT_SMALL), info, UI_WHITE, UI_EDGE,
                    UI_FONT_SMALL, 1);
            (void)msg_text(BANK_SUMMARY, 148, lab, (int)sizeof lab, 0);
            if (m.accuracy == 0 || m.always) {
                snprintf(info, sizeof info, "%s --", lab);
            } else {
                snprintf(info, sizeof info, "%s %d", lab, m.accuracy);
            }
            ui_text(c, ix + iw - 14 - ui_text_w(info, UI_FONT_SMALL), dy + 3 + ui_text_y(11, UI_FONT_SMALL),
                    info, UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
            if (g_party_forget_refused == shown && msg_text(BANK_SUMMARY, MSG_CANT_FORGET, d, (int)sizeof d, 0) != NULL
                && d[0] != '\0') {
                draw_wrapped(c, ix + 13, dy + 16, iw - 26, 10, (dh - 17) / 10, d, UI_FONT_SMALL, UI_WHITE,
                             UI_EDGE);
            } else {
                (void)msg_text(BANK_MOVE_DESC, mv, d, (int)sizeof d, 0);
                draw_wrapped(c, ix + 13, dy + 16, iw - 26, 10, (dh - 17) / 10, d, UI_FONT_SMALL, UI_LIGHT,
                             UI_EDGE);
            }
        }
    }
    /* FORGET while a move is picked; BACK puts it back, or GIVE UP gives
     * the new move up when none is */
    if (picking) {
        EidosUiRect r = { ix, nav_y, 140, 18 };

        st = busy ? 0 : eidos_ui_hit(r);
        ui_cmd_button(c, r.x, r.y, r.w, r.h, ui_tr("FORGET"), UI_PINK, (st & EIDOS_UI_HOVER) != 0);
        if (st & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 3);
        }
    }
    {
        int bw = picking ? 54 : 80;
        EidosUiRect r = { ix + iw - bw, nav_y, bw, 18 };

        st = busy ? 0 : eidos_ui_hit(r);
        ui_cmd_button(c, r.x, r.y, r.w, r.h, picking ? ui_tr("BACK") : ui_tr("GIVE UP"), UI_GREY,
                      (st & EIDOS_UI_HOVER) != 0);
        if (((st & EIDOS_UI_CLICK) || eidos_ui_right_click()) && !busy) {
            eidos_ui_press(BW_KEY_B, 3);
        }
    }
    draw_hints(c, picking ? hints_pick : hints_list, keys, 2);
}
