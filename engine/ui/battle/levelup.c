/*
 * engine/ui/battle/levelup.c -- the stat panel after a level, and the plates' names.
 */

#include "battle.h"

extern int ov093_BTLV_SCU_StepBallWindowOpen(int *state, void *scu) __attribute__((weak));
extern int ov093_BTLV_SCU_StepBallWindowRefresh(int *state, void *scu) __attribute__((weak));
extern int ov093_BTLV_SCU_StepBallWindowClose(int *state, void *scu) __attribute__((weak));
PlateAt g_bt_plate[3];
int g_bt_lv_anim, g_bt_lv_lift, g_bt_lv_vp = -1, g_bt_lv_shown;
u32 g_bt_lv_frame;

static int g_lv_phase;

/* Follow the scene unit's step; returns the phase to draw. */
int bt_levelup_phase(const Bt *b)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    u32 proc;

    if (scu == NULL) {
        g_lv_phase = LV_NONE;
        return LV_NONE;
    }
    proc = rd32(scu, 0xE4);
    if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowOpen)) {
        g_lv_phase = LV_GAINS;
    } else if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowRefresh)) {
        /* the step reads the new stats in its first run */
        if (g_lv_phase != LV_TOTALS) {
            g_lv_phase = (int)rd32(scu, 0xEC) >= 1 ? LV_TOTALS : LV_WAIT_TOTALS;
        }
    } else if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowClose)) {
        g_lv_phase = LV_NONE;
    } else if (g_lv_phase == LV_WAIT_TOTALS) {
        g_lv_phase = LV_TOTALS;
    }
    return g_lv_phase == LV_WAIT_TOTALS ? LV_GAINS : g_lv_phase;
}

/* The level-up for a theme that draws the battle whole: 0 none, 1 the gains, 2 the new figures. */
int bt_page_level_read(const Bt *b, UiBattleLevel *l, const u8 **poke)
{
    static const char *const names[6] = { "Max. HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    const int phase = bt_levelup_phase(b);
    MonView m;
    int i;

    *poke = NULL;
    if (scu == NULL || phase == LV_NONE) {
        return 0;
    }
    *poke = rdp(scu, 0x16C);
    bt_mon_view(gptr_ok(*poke) ? (u8 *)*poke : NULL, &m);
    for (i = 0; i < 6; i++) {
        l->value[i] = rd16(scu, 0x172 + i * 2);
        l->stat[i] = ui_tr(names[i]);
    }
    l->level = rd16(scu, 0x170) & 0xFF;
    l->mon.name = bt_page_keep(m.own);
    l->mon.species = m.species;
    l->mon.form = m.form;
    l->mon.gender = m.gender;
    l->mon.level = l->level;
    l->mon.hp = m.hp;
    l->mon.maxhp = m.maxhp;
    l->mon.status = UI_NO_VALUE;
    l->mon.icon = ui_mon_icon((u16)m.species, (u8)m.form, m.gender, 0);
    l->mon.icon2 = ui_mon_icon((u16)m.species, (u8)m.form, m.gender, 1);
    return phase == LV_GAINS ? 1 : 2;
}

void bt_levelup_draw(EidosUiCtx *c, const Bt *b, int phase)
{
    static const char *const names[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    const u8 *scu = rdp(b->core, 0x17C);
    const u8 *poke = scu != NULL ? rdp(scu, 0x16C) : NULL;
    int px = c->canvas->w - 176, py = c->canvas->h - 107, pw = 170;
    int themed = ui_theme_active_has_frame(), light = 0, font = themed ? UI_FONT_LARGE : UI_FONT_SMALL;
    int plate_h = 0, clipped = 0;
    EidosUiRect lv_clip;
    int rh = themed ? 15 : 13, h = 6 * rh + 8, y, i, on_field = 0, head = 0;
    int ty = ui_text_y(rh, font);

    for (i = 0; i < 3; i++) {
        if (g_bt_plate[i].poke != NULL && g_bt_plate[i].poke == poke) {
            px = g_bt_plate[i].x;
            py = g_bt_plate[i].y;
            pw = g_bt_plate[i].w;
            plate_h = g_bt_plate[i].h;
            on_field = 1;
        }
    }
    if (on_field) {
        /* one piece with the plate: the box ends on the plate's top edge */
        y = py - h + 1;
        if (themed) {
            /* under the plate, in the place it left: what shows is as tall
             * as the plate has risen */
            UiPart box;

            y = py + plate_h;
            box = (UiPart){ { px, y, pw, h }, 0, 0, 0, 0 };
            ui_push(c, 0, 0, &lv_clip);
            ui_clip(c, 0, y, c->canvas->w, g_bt_lv_lift);
            clipped = 1;
            (void)ui_part(c, "levelup", &box);
            light = box.light;
        } else {
            ui_panel(c, px, y, pw, h, UI_CUT_TL, 6, UI_BODY, UI_EDGE, 225);
        }
    } else {
        /* a Pokemon with no plate (benched, or Exp. Share): its own box
         * at the top left, with the name, gender and level */
        MonView m;
        char lv[16];
        int nx;

        bt_mon_view(gptr_ok((u8 *)poke) ? (u8 *)poke : NULL, &m);
        px = 8;
        pw = 150;
        head = 17;
        h += head;
        y = 26;
        if (themed) {
            UiPart box = { { px, y, pw, h }, 0, 0, 0, 0 };

            (void)ui_part(c, "levelup", &box);
            light = box.light;
        } else {
            ui_panel(c, px, y, pw, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 225);
        }
        /* (its own name, as the game's "X grew to Lv. N!" line) */
        if (light) {
            nx = ui_text(c, px + 10, y + 3, m.own, UI_RAW(0x202020u), (s32)UI_RAW(0xC4C4C4u), UI_FONT_LARGE, 1);
        } else
        nx = ui_text(c, px + 10, y + 3, m.own, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_gender(c, nx + 3, y + 3, m.gender, UI_FONT_LARGE);
        snprintf(lv, sizeof(lv), "%s%d", ui_tr("Lv."), rd16(scu, 0x170) & 0xFF);
        ui_text(c, px + pw - 10 - ui_text_w(lv, UI_FONT_SMALL), y + 5, lv, UI_LIGHT, UI_EDGE,
                UI_FONT_SMALL, 1);
        ui_fill(c, px + 8, y + head - 1, pw - 16, 1, UI_LIME, 255);
    }
    for (i = 0; i < 6; i++) {
        char val[16];
        int v = rd16(scu, 0x172 + i * 2);
        int ry = y + 5 + head + i * rh;

        snprintf(val, sizeof(val), phase == LV_GAINS ? "+%d" : "%d", v);
        if (themed) {
            /* a theme's box: the large letters, in its own colours */
            u32 lab = light ? UI_RAW(0x40404Au) : UI_RAW(0xD8D8D8u), sh = light ? UI_RAW(0xC4C4C4u) : UI_RAW(0x0C0C0Cu);
            u32 num = phase == LV_GAINS ? (light ? UI_RAW(0x008C3Cu) : UI_RAW(0x40F070u))
                                        : (light ? UI_RAW(0x202020u) : UI_RAW(0xFFFFFFu));

            ui_text(c, px + 10, ry + ty, ui_tr(names[i]), lab, (s32)sh, font, 1);
            ui_text(c, px + pw - 10 - ui_text_w(val, font), ry + ty, val, num, (s32)sh, font, 1);
            if (i > 0) {
                ui_fill(c, px + 8, ry - 1, pw - 16, 1, light ? UI_RAW(0x000000u) : UI_RAW(0xFFFFFFu), 34);
            }
            continue;
        }
        ui_text(c, px + 10, ry + ty, ui_tr(names[i]), UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
        ui_text(c, px + pw - 10 - ui_text_w(val, UI_FONT_SMALL), ry + ty, val,
                phase == LV_GAINS ? UI_HP_G : UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
        if (i > 0) {
            ui_fill(c, px + 8, ry - 1, pw - 16, 1, UI_EDGE, 160);
        }
    }
    if (clipped) {
        ui_pop(c, 0, 0, &lv_clip);
    }
}
u32 g_bt_msg_frame;                 /* the last frame with text          */

/*
 * The Ability plates (mock-up "ability_popup"): when a Pokemon's Ability
 * shows (Intimidate, Drought, ...) the game slides a plate in with the
 * Pokemon's name and the Ability (BTLV_SCU_StartAbilityPlate).  The game's
 * plate is left out with the rest of its 2D; the interface draws its own,
 * a dark tile with the blue edge and strip beside that Pokemon's side, with
 * the game's own printed words.  The words are what the game printed over
 * the plate's background: the pixels of the plate's bitmap that differ
 * from the background it was copied from, its letters in colour 1 and
 * their shadow in 2 (GF_FONT_SetTextColor(1, 2, 0)).
 *
 * BtlvScu (BtlvCore.sceneUnit +0x17C): namePlates[2] +0x090, 0x24 each:
 * bmp +0x04 (18 x 4 tiles, 144 x 32), templatePixels +0x10, isShown bit 0
 * of +0x22.  Plate 0 is the player's side, 1 the opponent's.
 */
/* The plates slide in from their side and out again, as the game's do: a
 * plate's words are kept while it leaves. */
#define ABILITY_SLIDE 8
/*
 * The flash: once the plate is in, its colours start at white and come back
 * by 2 sixteenths a frame, with a sound (BTLV_SCU_ProcNamePlate, step 4:
 * PALANM_RequestFade from 16 to 0).  Ours slides in with the game's (steps 2
 * and 3, phase +0x0D), so that the flash meets a plate that stands.
 * EIDOS_UI_ABILITY_FLASH=0: no flash, and the plate slides in once the
 * game's is in.
 */
static int ability_flash_on(void)
{
    static int on = -1;

    if (on < 0) {
        const char *v = getenv("EIDOS_UI_ABILITY_FLASH");

        on = v == NULL || v[0] != '0';
    }
    return on;
}
static struct {
    u8 words[32][144];          /* 1 a letter's pixel, 2 its shadow's */
    int x0, x1, y0, y1;
    int live;
    int early;                  /* 1: the game's own is still sliding in */
    int phase, flash;           /* the game's step seen last; 1: `lit` holds the flash's first frame */
    u32 since, gone, seen, lit;
} g_ability[2];

/* Side i's plate now: its words in g_ability, *t the frames since it came or (*leaving) since it began to leave,
 * *level how strong its flash is, 0 to 16.  0: none. */
static int ability_read(const u8 *scu, int i, u32 *t_out, int *leaving_out, int *level_out)
{
    u32 now = bw_input_frame_number();
    const u8 *pl = scu + 0x90 + 0x24 * i;
    const u8 *bmp = rdp(pl, 0x04), *tpl = rdp(pl, 0x10), *px;
    int xx, yy, leaving = 0, shown, phase = pl[0x0D], level = 0;
    u32 t;

    *level_out = 0;
    if (now - g_ability[i].seen > 60u) {
        g_ability[i].live = 0;          /* another battle: nothing leaves */
        g_ability[i].gone = now - ABILITY_SLIDE;
        g_ability[i].flash = 0;
    }
    g_ability[i].seen = now;
    shown = pl[0x22] & 1u;
    if (ability_flash_on()) {
        /* on its way in: from step 2 until the game marks it shown */
        g_ability[i].early = !shown && (phase == 2 || (phase == 3 && g_ability[i].early));
        shown = shown || g_ability[i].early;
        if (phase == 5 && g_ability[i].phase != 5) {
            g_ability[i].flash = 1;
            g_ability[i].lit = now;
        }
        if (g_ability[i].flash) {
            level = now - g_ability[i].lit < 8u ? 16 - 2 * (int)(now - g_ability[i].lit) : 0;
            g_ability[i].flash = level > 0;
        }
    }
    g_ability[i].phase = phase;
    shown = shown && bmp != NULL && tpl != NULL && (px = rdp(bmp, 0)) != NULL;
    if (shown) {
        int x0 = 144, x1 = 0, y0 = 32, y1 = 0;

        for (yy = 0; yy < 32; yy++) {
            for (xx = 0; xx < 144; xx++) {
                int v = ui_tile4_px(px, 144, xx, yy);

                v = (v == 1 || v == 2) && v != ui_tile4_px(tpl, 144, xx, yy) ? v : 0;
                g_ability[i].words[yy][xx] = (u8)v;
                if (v != 0) {
                    if (xx < x0) x0 = xx;
                    if (xx + 1 > x1) x1 = xx + 1;
                    if (yy < y0) y0 = yy;
                    if (yy + 1 > y1) y1 = yy + 1;
                }
            }
        }
        if (x1 <= x0) {
            return 0;                   /* nothing printed yet         */
        }
        g_ability[i].x0 = x0;
        g_ability[i].x1 = x1;
        g_ability[i].y0 = y0;
        g_ability[i].y1 = y1;
        if (!g_ability[i].live) {
            g_ability[i].live = 1;
            g_ability[i].since = now;
        }
        t = now - g_ability[i].since;
    } else {
        if (g_ability[i].live) {
            g_ability[i].live = 0;
            g_ability[i].gone = now;
        }
        t = now - g_ability[i].gone;
        if (t >= ABILITY_SLIDE) {
            return 0;
        }
        leaving = 1;
    }
    *t_out = t;
    *leaving_out = leaving;
    *level_out = level;
    return 1;
}

/* One of the plate's two lines (the game prints them from rows 7 and 18) as a picture; NULL: it is blank. */
static const UiImage *ability_line(int side, int line)
{
    static u8 px[2][2][32 * 144 * 4];
    static UiImage im[2][2];
    const int y0 = line == 0 ? 0 : 18, y1 = line == 0 ? 18 : 32;
    int x0 = 144, x1 = 0, a = 32, b = 0, x, y;

    for (y = y0; y < y1; y++) {
        for (x = 0; x < 144; x++) {
            if (g_ability[side].words[y][x] != 0) {
                x0 = x < x0 ? x : x0;
                x1 = x + 1 > x1 ? x + 1 : x1;
                a = y < a ? y : a;
                b = y + 1;
            }
        }
    }
    if (x1 <= x0) {
        return NULL;
    }
    for (y = a; y < b; y++) {
        for (x = x0; x < x1; x++) {
            u8 *p = &px[side][line][((size_t)(y - a) * (size_t)(x1 - x0) + (size_t)(x - x0)) * 4u];
            const int v = g_ability[side].words[y][x];

            p[0] = p[1] = p[2] = v == 1 ? 0xF0 : 0x18;
            p[3] = v != 0 ? 255 : 0;
        }
    }
    im[side][line] = (UiImage){ x1 - x0, b - a, px[side][line] };
    return &im[side][line];
}

/* The same for a theme that draws the battle whole. */
void bt_page_ability(const Bt *b, UiBattle *m)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    int i, leaving, level;
    u32 t;

    for (i = 0; i < 2 && scu != NULL; i++) {
        UiBattleAbility *a = &m->ability[i];

        if (!ability_read(scu, i, &t, &leaving, &level)) {
            continue;
        }
        a->who = ability_line(i, 0);
        a->name = ability_line(i, 1);
        a->up = a->name != NULL;
        a->age = leaving ? bw_input_frame_number() - g_ability[i].since : t;
        a->gone = leaving ? t : UI_NEVER;
    }
}

void bt_draw_name_plates(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    const UiThemeOps *theme = ui_theme_active();
    int i, w = c->canvas->w, h = c->canvas->h;

    if (scu == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        int x, y, xx, yy, pw, ph, tw, th, tx, ty, leaving = 0, level = 0;
        u32 t;

        if (!ability_read(scu, i, &t, &leaving, &level)) {
            continue;
        }
        tw = g_ability[i].x1 - g_ability[i].x0;
        th = g_ability[i].y1 - g_ability[i].y0;
        if (theme->battle_ability != NULL) {
            theme->battle_ability(c, l, i, tw, th, t, leaving, &tx, &ty);
        } else {
            /* Kosmos's: a dark tile with the blue edge and strip, from
             * its side's edge */
            int rr, off = t >= ABILITY_SLIDE ? 0 : (int)(ABILITY_SLIDE - t);

            pw = tw + 26;
            ph = th + 10;
            off = (leaving ? (int)t : off) * (pw + 8) / ABILITY_SLIDE;
            x = i == 0 ? 6 - off : w - 6 - pw + off;
            y = i == 0 ? h / 2 - 10 : 44;
            ui_panel(c, x, y, pw, ph, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x008BACu, 240);
            for (rr = 3; rr < ph - 3; rr++) {
                int left = 3 + (rr < 8 ? 8 - rr : 0);

                if (left < 6) {
                    ui_fill(c, x + left, y + rr, 6 - left, 1, 0x008BACu, 255);
                }
            }
            tx = x + 14;
            ty = y + 5;
        }
        for (yy = g_ability[i].y0; yy < g_ability[i].y1; yy++) {
            for (xx = g_ability[i].x0; xx < g_ability[i].x1; xx++) {
                int v = g_ability[i].words[yy][xx];

                if (v != 0) {
                    ui_fill(c, tx + xx - g_ability[i].x0, ty + yy - g_ability[i].y0, 1, 1,
                            v == 1 ? UI_WHITE : 0x464850u, 255);
                }
            }
        }
        if (level > 0 && !leaving) {
            if (theme->battle_ability_flash != NULL) {
                theme->battle_ability_flash(c, l, i, tw, th, t, level * 255 / 16);
            } else if (theme->battle_ability == NULL) {
                /* the tile alone, inside its blue edge */
                ui_panel(c, tx - 14, ty - 5, tw + 26, th + 10, UI_CUT_TL | UI_CUT_BR, 6, 0xE6F8FFu, 0x8CE0FFu,
                         level * 255 / 16);
            }
        }
    }
}
