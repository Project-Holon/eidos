/*
 * engine/ui/party/pages.c -- the summary's pages: the card, the stats, the moves.
 */

#include "party.h"

extern u32   POKE_TOOL_GetExpForLevel(u32 species, u32 form, u32 level) BW_WEAK;
extern u32   WAZA_TOOL_GetParam(u32 move, u32 param) BW_WEAK;
extern u32   WAZA_TOOL_IsAlwaysHit(u16 move) BW_WEAK;

/*
 * Outside a battle the game reads a move's record and a level's experience
 * from its files at every call, some 25 reads a frame on the summary.  What a
 * page read is kept while the page is up, and read again when one opens: a
 * restart of the game or a mod's change shows then.
 */
#define KEPT_MOVES 16

static int kept_stale(u32 *seen)
{
    const u32 now = bw_input_frame_number();
    const int stale = now - *seen > 30u;

    *seen = now;
    return stale;
}

u32 party_exp_for_level(u32 species, u32 form, u32 level)
{
    static struct { u32 key, exp; } kept[4];
    static u32 seen;
    const u32 key = species | form << 16 | level << 24;     /* (never 0: a level is 1 or more) */

    if (kept_stale(&seen)) {
        memset(kept, 0, sizeof kept);
    }
    if (kept[level & 3u].key != key) {
        kept[level & 3u].key = key;
        kept[level & 3u].exp = POKE_TOOL_GetExpForLevel(species, form, level);
    }
    return kept[level & 3u].exp;
}

/* A Pokemon's points: `now` of the `all` its level takes (both 0 at level 100
 * and for an Egg); returns the points to the next level. */
u32 party_exp_bar(void *mon, int *now, int *all)
{
    const u32 species = pv(mon, P_SPECIES), form = pv(mon, P_FORM), level = pv(mon, P_LEVEL), exp = pv(mon, P_EXP);
    u32 cur, next;

    *now = *all = 0;
    if (level < 1u || level >= 100u || pv(mon, P_IS_EGG) != 0 || POKE_TOOL_GetExpForLevel == NULL) {
        return 0;
    }
    cur = party_exp_for_level(species, form, level);
    next = party_exp_for_level(species, form, level + 1u);
    if (next > cur) {
        *all = (int)(next - cur);
        *now = exp > cur ? (int)(exp - cur) : 0;
    }
    return next > exp ? next - exp : 0;
}

void party_move_info(u32 move, MoveInfo *mi)
{
    static struct { u32 move; MoveInfo info; } kept[KEPT_MOVES];
    static u32 seen;

    mi->type = UI_TYPE_UNKNOWN;
    mi->klass = 0;
    mi->power = 0;
    mi->accuracy = 0;
    mi->always = 0;
    if (WAZA_TOOL_GetParam == NULL || move == 0) {
        return;
    }
    if (kept_stale(&seen)) {
        memset(kept, 0, sizeof kept);
    }
    if (kept[move % KEPT_MOVES].move == move) {
        *mi = kept[move % KEPT_MOVES].info;
        return;
    }
    mi->type = kit_type((int)WAZA_TOOL_GetParam(move, 0));
    mi->klass = (int)WAZA_TOOL_GetParam(move, 2);
    mi->power = (int)WAZA_TOOL_GetParam(move, 3);
    mi->accuracy = (int)WAZA_TOOL_GetParam(move, 4);
    mi->always = WAZA_TOOL_IsAlwaysHit != NULL ? (int)WAZA_TOOL_IsAlwaysHit((u16)move) : 0;
    kept[move % KEPT_MOVES].move = move;
    kept[move % KEPT_MOVES].info = *mi;
}

/* ---- the left card: name, picture, types, number, OT, item ---- */

void party_draw_card(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                      const EidosUiFrame *in)
{
    char nick[40], tmp[64];
    int nx, species = (int)pv(s->mon, P_SPECIES), form = (int)pv(s->mon, P_FORM);
    const UiImage *img;
    int k, picx, picy, picw, ty, t1, t2, ry, column;
    int gender = gender_of(s->mon);

    /* a theme's is a column: its rows at its foot */
    column = ui_box(c, "summary-card", x, y, w, h, &ui_look_summary_card);
    mon_nick(s->mon, nick, (int)sizeof nick);
    ty = ui_text_y(16, UI_FONT_LARGE);
    nx = ui_text(c, x + 6, y + 3 + ty, nick, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    if (!s->egg) {
        char lv[16];

        ui_gender(c, nx + 3, y + 3 + ty, gender, UI_FONT_LARGE);
        snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), (int)pv(s->mon, P_LEVEL));
        ui_text(c, x + w - 6 - ui_text_w(lv, UI_FONT_SMALL), y + 3 + ui_text_y(16, UI_FONT_SMALL),
                lv, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
    }

    /* the picture: the game's 3D model cannot be copied, so the party icon
     * grows by a whole number */
    img = ui_mon_icon((u16)species, (u8)form, gender, (int)((in->frame / 24) & 1));
    if (w > 130 && !s->egg && ui_mon_front((u16)species, (u8)form, gender, mon_shiny(s->mon)) != NULL) {
        img = ui_mon_front((u16)species, (u8)form, gender, mon_shiny(s->mon));     /* a wide card: its picture */
    }
    picw = w - 12;
    k = fit_scale(img != NULL ? img->w : 32, picw);
    {
        int ih = img != NULL ? img->h : 32;
        int room_h = h - 22 - 2 - 3 - 16 - 2 * 17 - 4;     /* two rows stay */

        if (k * ih > room_h) {
            k = room_h / ih;
        }
        if (k < 1) k = 1;
    }
    picx = x + (w - (img != NULL ? img->w * k : 32)) / 2;
    picy = y + 22 + 2;
    if (column && !s->egg) {
        /* the rows at the foot, the tags over them, the picture in the
         * middle of the room above; its shadow under its feet */
        int iw = img != NULL ? img->w : 32, ih = img != NULL ? img->h : 32;
        int rows_y = y + h - 3 * 17 - 2, tags_y = rows_y - 19, room = tags_y - 8 - picy, foot = ih, yy, xx;

        k = fit_scale(iw, picw);
        while (k > 1 && k * ih > room) {
            k--;
        }
        if (img != NULL && img->rgba != NULL) {
            for (yy = ih - 1; yy > 0; yy--) {
                for (xx = 0; xx < iw; xx++) {
                    if (img->rgba[((size_t)yy * (size_t)iw + (size_t)xx) * 4u + 3u] != 0) {
                        break;
                    }
                }
                if (xx < iw) {
                    break;
                }
            }
            foot = yy + 1;
        }
        picx = x + (w - iw * k) / 2;
        picy += (room - ih * k) / 2 > 0 ? (room - ih * k) / 2 : 0;
        ui_ellipse(c, x + w / 2 - 30 * k / 2, picy + foot * k - 5, 30 * k, 10, 0x0A0A0Au, UI_NONE, 255);
        if (img != NULL) {
            ui_image(c, picx, picy, img, k);
        }
        ry = tags_y;
    } else {
        ui_ellipse(c, x + w / 2 - 26, picy + (img != NULL ? img->h * k : 32) - 8, 52, 12,
                   0x0A0A0Au, UI_NONE, 255);
        if (img != NULL) {
            ui_image(c, picx, picy, img, k);
        }
        ry = picy + (img != NULL ? img->h * k : 32) + 3;
    }

    if (!s->egg) {
        t1 = kit_type((int)pv(s->mon, P_TYPE1));
        t2 = kit_type((int)pv(s->mon, P_TYPE2));
        if (getenv("EIDOS_UI_DEBUG") != NULL) {
            fprintf(stderr, "party: types %d %d species %d\n", t1, t2, species);
        }
        if (t2 != t1) {
            int tw = (w - 16) / 2;

            ui_type_tag(c, x + 6, ry, tw, t1);
            ui_type_tag(c, x + w - 6 - tw, ry, tw, t2);
        } else {
            ui_type_tag(c, x + (w - 60) / 2, ry, 60, t1);
        }
    }
    ry += column && !s->egg ? 19 : 16;
    /* number, original trainer, held item */
    if (!s->egg) {
        u32 dex = (u32)species;
        const void *info = rdp(s->work, SW_INFO);

        if (rd32(s->param, SP_NATIONAL) == 0 && info != NULL) {
            const u16 *tab = (const u16 *)rdp(info, IW_DEXTABLE);

            if (tab != NULL && species < 650) {
                dex = tab[species];
            }
        }
        snprintf(tmp, sizeof tmp, "%03u", (unsigned)dex);
        (void)msg_text(BANK_SUMMARY, 8, nick, (int)sizeof nick, 0);
        if (ry + 17 * 3 <= y + h) {         /* the number only when all three rows fit */
            ui_info_row(c, x + 4, ry, w - 8, nick, tmp);
            ry += 17;
        }
    }
    mon_ot(s->mon, tmp, (int)sizeof tmp);
    (void)msg_text(BANK_SUMMARY, 13, nick, (int)sizeof nick, 0);
    ui_info_row(c, x + 4, ry, w - 8, nick, tmp);
    ry += 17;
    {
        u32 item = pv(s->mon, P_ITEM);

        (void)msg_text(BANK_SUMMARY, 4, nick, (int)sizeof nick, 0);
        if (item != 0) {
            (void)msg_text(BANK_ITEM, item, tmp, (int)sizeof tmp, 0);
        } else {
            (void)msg_text(BANK_SUMMARY, 6, tmp, (int)sizeof tmp, 0);
        }
        ui_info_row(c, x + 4, ry, w - 8, nick, tmp);
    }
}

/* Nature sign for stat_slot (0=HP, 1=Atk, 2=Def, 3=SpA, 4=SpD, 5=Spe). */
int party_nature_stat_sign(u32 nature, int stat_slot)
{
    static const int k_nat_map[6] = { -1, 0, 1, 3, 4, 2 };
    int up, dn, m;

    if (nature >= 25u || stat_slot < 0 || stat_slot >= 6) return 0;
    m = k_nat_map[stat_slot];
    if (m < 0) return 0;
    up = (int)(nature / 5u);
    dn = (int)(nature % 5u);
    if (up == dn) return 0;
    return m == up ? 1 : (m == dn ? -1 : 0);
}

/* Neutral (pre-nature) stat value and absolute delta from nature. */
u32 party_nature_stat_base(u32 val, int sign)
{
    if (sign > 0) return (val * 10u + 10u) / 11u;
    if (sign < 0) return (val * 10u + 8u) / 9u;
    return val;
}

/* What the nature adds to or takes from one stat (stat_slot: 0=HP, 1=Atk, 2=Def, 3=SpA, 4=SpD, 5=Spe), as
 * "+31" or "-22" in `out`; the sign, 0 (and an empty `out`) when the nature leaves the stat as it is. */
int party_nature_delta_text(void *mon, int stat_slot, char *out, int size)
{
    static const u32 k_id[6] = { 0, P_ATK, P_DEF, P_SPA, P_SPD, P_SPE };
    int sign = party_nature_stat_sign(pv(mon, P_NATURE), stat_slot);
    u32 v, base;

    out[0] = '\0';
    if (sign == 0) {
        return 0;
    }
    v = pv(mon, k_id[stat_slot]);
    base = party_nature_stat_base(v, sign);
    if (sign > 0) {
        snprintf(out, (size_t)size, "+%d", v > base ? (int)(v - base) : 0);
    } else {
        snprintf(out, (size_t)size, "-%d", base > v ? (int)(base - v) : 0);
    }
    return sign;
}

/* Info page: OT, ID, EXP, nature and met text. */
void party_draw_info_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h)
{
    char tmp[128], lab[48], val[80];
    u32 level = pv(s->mon, P_LEVEL), exp = pv(s->mon, P_EXP);
    u32 species = pv(s->mon, P_SPECIES), form = pv(s->mon, P_FORM);
    u32 cur = 0, next = 0;
    int yy = y;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY2, UI_EDGE, 255);
    if (s->egg) {
        draw_wrapped(c, x + 8, y + 8, w - 16, 16, 4,
                     ui_tr("What will hatch from this Egg? It will take some time."),
                     UI_FONT_LARGE, UI_WHITE, UI_EDGE);
        return;
    }
    yy = y + 6;
    (void)msg_text(BANK_SUMMARY, 10, lab, (int)sizeof lab, 0);
    (void)msg_text(BANK_SPECIES, species, val, (int)sizeof val, 0);
    ui_info_row(c, x + 6, yy, w - 12, lab, val);
    yy += 17;
    (void)msg_text(BANK_SUMMARY, 15, lab, (int)sizeof lab, 0);
    snprintf(val, sizeof val, "%05u", (unsigned)(pv(s->mon, P_OT_ID) & 0xFFFFu));
    ui_info_row(c, x + 6, yy, w - 12, lab, val);
    yy += 17;
    (void)msg_text(BANK_SUMMARY, 17, lab, (int)sizeof lab, 0);
    snprintf(val, sizeof val, "%u", (unsigned)exp);
    ui_info_row(c, x + 6, yy, w - 12, lab, val);
    yy += 17;
    if (POKE_TOOL_GetExpForLevel != NULL) {
        cur = party_exp_for_level(species, form, level);
        next = party_exp_for_level(species, form, level + 1);
    }
    (void)msg_text(BANK_SUMMARY, 19, lab, (int)sizeof lab, 0);
    snprintf(val, sizeof val, "%u", (unsigned)(next > exp ? next - exp : 0));
    ui_info_row(c, x + 6, yy, w - 12, lab, val);
    yy += 17;
    if (next > cur && level < 100) {
        ui_text(c, x + 8, yy + ui_text_y(10, UI_FONT_SMALL), ui_tr("EXP"), UI_SKY, UI_NAVY,
                UI_FONT_SMALL, 1);
        ui_bar(c, x + 34, yy + 3, w - 46, 5, (int)(exp > cur ? exp - cur : 0),
               (int)(next - cur));
    }
    yy += 14;
    /* nature, deltas, and where it was met */
    if (msg_text(BANK_MEMO, pv(s->mon, P_NATURE), tmp, (int)sizeof tmp, 0)[0] == '\0') {
        (void)msg_text(BANK_NATURE, pv(s->mon, P_NATURE), val, (int)sizeof val, 0);
        snprintf(tmp, sizeof tmp, ui_trf("%s nature."), val);
    }
    ui_text(c, x + 8, yy + ui_text_y(14, UI_FONT_LARGE), tmp, UI_WHITE, UI_EDGE,
            UI_FONT_LARGE, 1);
    yy += 15;
    {
        u32 loc = pv(s->mon, P_MET_LOC);
        char place[64];

        (void)msg_text(BANK_PLACE, loc, place, (int)sizeof place, 0);
        if (place[0] != '\0') {
            snprintf(tmp, sizeof tmp, ui_trf("Met at %s, Lv. %u."), place, (unsigned)pv(s->mon, P_MET_LEVEL));
            draw_wrapped(c, x + 8, yy + 2, w - 16, 14, 2, tmp, UI_FONT_MEDIUM, UI_LIGHT, UI_EDGE);
        }
    }
}

const int k_party_slot_tap_y[5] = { 32, 64, 96, 128, 176 };
static int g_sum_big;           /* the fused summary: descriptions in the medium letters */

void party_draw_moves(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                       int rowh, const EidosUiFrame *in)
{
    int i, n = s->slot_count > 4 ? 5 : 4;
    int shown_move = 0, hov = -1, yy = y;
    MoveInfo mi;
    char name[64], d[300], tmp[32];
    int detail_y;
    u32 newmove = rd16(s->param, SP_NEWMOVE);

    static int drag_from = -1;
    int px, py, pressed, released;

    (void)eidos_ui_pointer(&px, &py, &pressed, &released);
    g_party_move_hover = -1;
    for (i = 0; i < n; i++) {
        u32 mv = i < 4 ? bv(s->box, P_MOVE1 + (u32)i) : newmove;
        EidosUiRect r;
        int hit, sel, over;

        r.x = x; r.y = yy; r.w = w; r.h = rowh;
        sel = (!s->input_enabled && s->cursor == i) || (drag_from == i && eidos_ui_held());
        over = px >= r.x && py >= r.y && px < r.x + r.w && py < r.y + r.h;
        if (mv != 0) {
            MoveInfo m2;

            hit = eidos_ui_hit(r);
            if (hit & EIDOS_UI_HOVER) {
                hov = i;
            }
            /* A move dragged onto another swaps them, as the game's drag
             * on its own screen does (P_STA_SKILL_HandleTouch); a click
             * only showed a move, so the order could not be changed with
             * the mouse or a finger (#24). */
            if (pressed && over && i < 4) {
                drag_from = i;
            }
            if (released && over && i < 4 && drag_from >= 0 && drag_from != i && s->seq == 4) {
                eidos_ui_drag(76, k_party_slot_tap_y[drag_from], 76, k_party_slot_tap_y[i]);
                drag_from = -1;
            }
            if ((hit & EIDOS_UI_CLICK) && s->seq == 4) {
                eidos_ui_tap(76, k_party_slot_tap_y[i], 3);
            }
            party_move_info(mv, &m2);
            (void)msg_text(BANK_MOVE, mv, name, (int)sizeof name, 0);
            if (ui_move_name_modern((int)mv, name) != NULL) {
                snprintf(name, sizeof name, "%s", ui_move_name_modern((int)mv, name));
            }
            ui_move_row(c, x, yy, w, m2.type, name,
                        i < 4 ? (int)bv(s->box, P_PP1 + (u32)i) : 0,
                        i < 4 ? (int)bv(s->box, P_MAXPP1 + (u32)i) : 0, sel || hov == i);
            if (i == 4) {
                ui_text(c, x + w - 44, yy + ui_text_y(rowh, UI_FONT_SMALL), ui_tr("NEW"), UI_CYAN,
                        UI_NAVY, UI_FONT_SMALL, 1);
            }
        } else {
            ui_move_row(c, x, yy, w, 0, NULL, 0, 0, 0);
        }
        yy += rowh + 3;
    }
    g_party_move_hover = hov;
    if (released || !eidos_ui_held()) {
        drag_from = released ? -1 : drag_from;
    }

    /* the move under the pointer, else the chosen one, else the first */
    if (hov >= 0) {
        shown_move = hov;
    } else if (!s->input_enabled && s->cursor < 5) {
        shown_move = s->cursor;
    }
    {
        u32 mv = shown_move < 4 ? bv(s->box, P_MOVE1 + (u32)shown_move) : newmove;

        detail_y = yy + 1;
        if (mv == 0 || detail_y + 30 > y + h) {
            return;
        }
        party_move_info(mv, &mi);
        ui_panel(c, x, detail_y, w, y + h - detail_y, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2,
                 UI_EDGE, 255);
        ui_category_icon(c, x + 5, detail_y + 4, kit_class(mi.klass));
        (void)msg_text(BANK_SUMMARY, 147, tmp, (int)sizeof tmp, 0);
        snprintf(name, sizeof name, "%s %s", tmp, mi.power <= 1 ? "--" : "");
        if (mi.power > 1) {
            snprintf(name, sizeof name, "%s %d", tmp, mi.power);
        }
        ui_text(c, x + 25, detail_y + 3 + ui_text_y(11, UI_FONT_SMALL), name, UI_WHITE,
                UI_EDGE, UI_FONT_SMALL, 1);
        (void)msg_text(BANK_SUMMARY, 148, tmp, (int)sizeof tmp, 0);
        if (mi.accuracy == 0 || mi.always) {
            snprintf(name, sizeof name, "%s --", tmp);
        } else {
            snprintf(name, sizeof name, "%s %d", tmp, mi.accuracy);
        }
        ui_text(c, x + w - 6 - ui_text_w(name, UI_FONT_SMALL),
                detail_y + 3 + ui_text_y(11, UI_FONT_SMALL), name, UI_WHITE, UI_EDGE,
                UI_FONT_SMALL, 1);
        {
            int lh = g_sum_big ? 16 : 11;
            int ty = detail_y + (g_sum_big ? 20 : 17), lines = (y + h - ty - 2) / lh;

            (void)msg_text(BANK_MOVE_DESC, mv, d, (int)sizeof d, 0);
            if (lines > 0) {
                draw_wrapped(c, x + 6, ty, w - 12, lh, lines, d, g_sum_big ? UI_FONT_LARGE : UI_FONT_SMALL, UI_LIGHT,
                             UI_EDGE);
            }
        }
    }
    (void)in;
}

/* The stats: HP, then the five, one each `pitch` lines.  Returns the line
 * under them. */
int party_draw_stats(EidosUiCtx *c, const SummaryView *s, int x, int y, int colw, int pitch)
{
    static const u32 stat_id[5] = { P_ATK, P_DEF, P_SPA, P_SPD, P_SPE };
    u32 hp = pv(s->mon, P_HP), maxhp = pv(s->mon, P_MAXHP);
    char lab[32], val[32];
    int i, yy = y, maxstat = 1;

    ui_panel(c, x, yy, colw, 17, UI_CUT_TL | UI_CUT_BR, 4, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 6, yy + ui_text_y(17, UI_FONT_LARGE), ui_tr("HP"), UI_LIME, UI_DEX3, UI_FONT_LARGE, 1);
    snprintf(val, sizeof val, "%u/%u", (unsigned)hp, (unsigned)maxhp);
    ui_bar(c, x + 26, yy + 6, colw - 32 - ui_text_w(val, UI_FONT_SMALL) - 4, 5, (int)hp, (int)maxhp);
    ui_text(c, x + colw - 6 - ui_text_w(val, UI_FONT_SMALL), yy + ui_text_y(17, UI_FONT_SMALL),
            val, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
    yy += pitch + 2;
    for (i = 0; i < 5; i++) {
        if ((int)pv(s->mon, stat_id[i]) > maxstat) {
            maxstat = (int)pv(s->mon, stat_id[i]);
        }
    }
    {
        u32 nature = pv(s->mon, P_NATURE);
        int den = maxstat * 3 / 2;
        int show_nat = ev_iv_enabled();
        int kosmos = show_nat && is_kosmos_theme();
        int bw = colw - 92;

        for (i = 0; i < 5; i++) {
            u32 v = pv(s->mon, stat_id[i]);
            int sign = show_nat ? party_nature_stat_sign(nature, i + 1) : 0;
            u32 base = party_nature_stat_base(v, sign);
            int bar_num = sign > 0 ? (int)base : (int)v;

            (void)msg_text(BANK_SUMMARY, 111 + (u32)i, lab, (int)sizeof lab, 0);
            if (kosmos) {
                /* Kosmos: label + value on top, full-width stat bar along the bottom edge */
                int bx = x + 4, bbw = colw - 8;

                snprintf(val, sizeof val, "%u", (unsigned)v);
                ui_panel(c, x, yy, colw, 16, UI_CUT_TL | UI_CUT_BR, 3, UI_BODY2, UI_EDGE, 255);
                ui_text(c, x + 5, yy + 2, lab, UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
                if (sign != 0) {
                    /* what the nature adds or takes, beside the stat's name */
                    int sx = x + 5 + ui_text_w(lab, UI_FONT_SMALL) + 3;
                    char delta[12];

                    (void)party_nature_delta_text(s->mon, i + 1, delta, (int)sizeof delta);
                    ui_text(c, sx, yy + 2, delta, nature_stat_color(sign, UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
                }
                ui_text(c, x + colw - 5 - ui_text_w(val, UI_FONT_SMALL), yy + 2,
                        val, UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
                if (bbw > 4 && den > 0) {
                    int fw_v = (int)((long)bbw * ((int)v > den ? den : (int)v) / den);
                    int fw_b = (int)((long)bbw * ((int)base > den ? den : (int)base) / den);
                    int fw_main = sign > 0 ? fw_b : fw_v;

                    if (fw_v < 1) fw_v = 1;
                    if (fw_b < 1) fw_b = 1;
                    if (fw_main < 1) fw_main = 1;
                    ui_fill(c, bx, yy + 12, bbw, 3, UI_BODY, 255);
                    ui_fill(c, bx, yy + 12, fw_main, 3, UI_SKY, 255);
                    if (sign > 0) {
                        int gw = fw_v - fw_b;

                        if (gw < 2) gw = 2;
                        if (fw_b + gw > bbw) gw = bbw - fw_b;
                        if (gw > 0) {
                            ui_fill(c, bx + fw_b, yy + 12, gw, 3, UI_NAT_UP, 255);
                        }
                    } else if (sign < 0) {
                        int lw = fw_b - fw_v;

                        if (lw < 2) lw = 2;
                        if (fw_v + lw > bbw) lw = bbw - fw_v;
                        if (lw > 0) {
                            ui_fill(c, bx + fw_v, yy + 12, lw, 3, UI_NAT_DN, 150);
                        }
                    }
                }
            } else {
                ui_stat_row(c, x, yy, colw, lab, (int)v, bar_num, den, UI_SKY);
                if (sign != 0) {
                    /* what the nature adds or takes, beside the stat's name */
                    int sx = x + 6 + ui_text_w(lab, UI_FONT_MEDIUM) + 2;
                    int sy = yy + ui_text_y(15, UI_FONT_SMALL);
                    char delta[12];

                    (void)party_nature_delta_text(s->mon, i + 1, delta, (int)sizeof delta);
                    ui_text(c, sx, sy, delta, nature_stat_color(sign, UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
                    if (bw >= 4 && den > 0) {
                        int inner = bw - 2;
                        int fw_v = (int)((long)inner * ((int)v > den ? den : (int)v) / den);
                        int fw_b = (int)((long)inner * ((int)base > den ? den : (int)base) / den);

                        if (fw_v < 1) fw_v = 1;
                        if (fw_b < 1) fw_b = 1;
                        if (sign > 0) {
                            int gw = fw_v - fw_b;

                            if (gw < 2) gw = 2;
                            if (fw_b + gw > inner) gw = inner - fw_b;
                            if (gw > 0) {
                                ui_fill(c, x + 85 + fw_b, yy + 6, gw, 3, UI_NAT_UP, 255);
                            }
                        } else {
                            int lw = fw_b - fw_v;

                            if (lw < 2) lw = 2;
                            if (fw_v + lw > inner) lw = inner - fw_v;
                            if (lw > 0) {
                                ui_fill(c, x + 85 + fw_v, yy + 6, lw, 3, UI_NAT_DN, 150);
                            }
                        }
                    }
                }
            }
            yy += pitch;
        }
    }
    return yy;
}

/* The ability, with its description. */
void party_draw_ability(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h)
{
    u32 ability = pv(s->mon, P_ABILITY);
    char d[300], ab[64];

    if (h < 22) {
        return;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
    (void)msg_text(BANK_ABILITY, ability, ab, (int)sizeof ab, 0);
    ui_text(c, x + 6, y + 2 + ui_text_y(13, UI_FONT_LARGE), ab, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    (void)msg_text(BANK_ABILITY_D, ability, d, (int)sizeof d, 0);
    if (h >= 34) {
        int lh = g_sum_big ? 16 : 11;

        draw_wrapped(c, x + 6, y + (g_sum_big ? 20 : 17), w - 12, lh, (h - (g_sum_big ? 22 : 19)) / lh, d,
                     g_sum_big ? UI_FONT_LARGE : UI_FONT_SMALL, UI_LIGHT, UI_EDGE);
    }
}

void party_draw_skills_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                             const EidosUiFrame *in)
{
    int colw = w * 40 / 100, yy;

    yy = party_draw_stats(c, s, x, y, colw, 17);
    party_draw_ability(c, s, x, yy, colw, y + h - yy);
    party_draw_moves(c, s, x + colw + 6, y, w - colw - 6, h, 19, in);
}

/* INFO and SKILLS on one screen, over its whole height.  Left: the facts,
 * the stats under them.  Right: the moves, the chosen move's card, the
 * ability. */
#define INFO_H 140

void party_draw_one_screen(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                            const EidosUiFrame *in)
{
    int lw = w * 46 / 100, rx = x + lw + 6, rw = w - lw - 6;
    int pitch = (h - INFO_H - 6 - 2) / 6, mvh = 4 * 22 + 1, abh;

    pitch = pitch < 17 ? 17 : pitch > 24 ? 24 : pitch;
    party_draw_info_page(c, s, x, y, lw, INFO_H);
    (void)party_draw_stats(c, s, x, y + INFO_H + 6, lw, pitch);
    abh = (h - mvh) * 42 / 100;
    abh = abh < 58 ? 58 : abh > 76 ? 76 : abh;
    g_sum_big = 1;
    party_draw_moves(c, s, rx, y, rw, h - abh - 6, 19, in);
    party_draw_ability(c, s, rx, y + h - abh, rw, abh);
    g_sum_big = 0;
}

void party_draw_forget_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                             const EidosUiFrame *in)
{
    /* choose a move to forget: the game's page 3, moves only */
    party_draw_moves(c, s, x, y, w, h, 19, in);
}
