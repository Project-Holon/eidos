/*
 * games/bw2/ui/cgear.c -- the C-Gear's sheet under the field's bar.
 *
 * Black's has a board of hexagons; this game's (ov079 c_gear.c) has five
 * rings and three buttons that the player moves.  A theme with pages for it
 * draws the menu (field/cgear_menu.c), the page that changes its looks and
 * the question of its power; the others show the game's lower screen, where
 * the pointer is the stylus.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "field/cgear_page.h"
#include "field/field.h"
#include "assets.h"
#include "choice_list.h"
#include "game_text.h"
#include "input.h"
#include "key_move.h"
#include "kit.h"
#include "overlay.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "own_text.h"

int cgear_ui_tile(int i, const char **name, int *state)
{
    (void)i; (void)name; (void)state;
    return 0;
}

int cgear_ui_press(int i)
{
    (void)i;
    return 0;
}

int field_cgear_drop(EidosUiCtx *c, const EidosUiFrame *in, int cw, int top,
                     int wireless_lit, int online_lit, int on)
{
    (void)wireless_lit; (void)online_lit; (void)on;
    return field_lower_sheet(c, in, cw, c->canvas->h, top) < 0;
}

/* ---- the game's C-Gear ---------------------------------------------------- */

#define GEAR_OVERLAY   79
#define GEAR_SAVE      0x018u   /* CGearWork (ov079 c_gear_types.h)            */
#define GEAR_COMMAND   0x108u
#define GEAR_RING_RGB  0x18Cu   /* u16 [6 colours][9], the first is the ring's */
#define GEAR_EDGE_RGB  0x1F8u   /* u16 [6 colours][16], the second             */
#define GEAR_SHAPE     0x300u
#define GEAR_PLACES    0x301u
#define GEAR_PANELS    0x304u   /* a ring's colour, [5]: the edge's            */
#define GEAR_THEME     0x30Au
#define GEAR_ON        0x30Bu   /* commEnabled: off, the game takes the power button alone (powerOn is about its marks) */

#define PLACES      42          /* where a button can stand                    */
#define NO_PLACE    0xFFu
#define EDGE        5           /* the row and the panel of the edge           */
#define SHAPES      6           /* the row of the buttons' shapes              */
#define SE_CHANGE   0x628       /* C_GEAR_UpdateTouch's                        */
#define SE_MOVE     0x548

extern int ov079_C_GEAR_IsIdle(void *work) WEAK;
extern int ov079_C_GEAR_IsAnyIndicatorShown(void *work) WEAK;
extern void ov079_C_GEAR_LoadPanelColors(void *work, u8 panel, u8 color) WEAK;
extern void ov079_C_GEAR_LoadSkinColors(void *work, int color) WEAK;
extern void ov079_C_GEAR_LoadSkinSprites(void *work) WEAK;
extern u32 ov079_C_GEAR_FindMarkerPosition(void *work, int marker, u8 x, u8 y) WEAK;
extern void ov079_C_GEAR_PlaceMarker(void *work, int marker, int place) WEAK;
extern void ov079_C_GEAR_SetMarkerPosition(void *work, int marker, s16 x, s16 y) WEAK;
extern void CGEAR_SAVE_SetPanel(void *save, u32 place, u32 panel) WEAK;
extern void CGEAR_SAVE_SetColor(void *save, s32 marker, u8 place) WEAK;
extern void CGEAR_SAVE_SetPowerSetting(void *save, u8 shape) WEAK;
extern const u8 (*bw_dsref_ov079_gCGearMarkerPlaces)[3] WEAK;    /* x, y, the ring it stands on */

static int gear_there(void)
{
    return g_field_cgear_panel != NULL && bw_overlay_is_loaded(GEAR_OVERLAY) && rdp(g_field_cgear_panel, GEAR_SAVE) != NULL
        && ov079_C_GEAR_IsIdle != NULL && ov079_C_GEAR_IsAnyIndicatorShown != NULL;
}

int cgear_page_on(void)
{
    return gear_there() && UI_THEME_PAGE(cgear);
}

#define KEPT_SIZE (256u * 192u * 4u)

/* The C-Gear's own screen, as the game keeps it; with the question of its
 * power on that screen (`in` NULL) as it was last seen. */
static const UiImage *gear_picture(const EidosUiFrame *in)
{
    static UiImage im;
    static u8 *kept;                    /* (not a static array: the 32-bit program has no room for it) */
    static int any;

    if (in != NULL) {
        im.rgba = eidos_ui_screen(in, 1);
        kept = kept != NULL ? kept : (u8 *)malloc(KEPT_SIZE);
        if (im.rgba != NULL && kept != NULL) {
            memcpy(kept, im.rgba, KEPT_SIZE);
            any = 1;
        }
    } else {
        im.rgba = any ? kept : NULL;
    }
    im.w = 256;
    im.h = 192;
    return im.rgba != NULL ? &im : NULL;
}

/* Bank 24 or 25 of the menus' texts, a line's own breaks as blanks (`lines`: kept). */
static const char *gear_text(int bank, int index, int lines)
{
    static struct {
        char text[512];
        u32 gen;
        int bank, index, lines;
    } k[4];
    static int next;
    char *s;
    int i;

    for (i = 0; i < 4; i++) {
        if (k[i].bank == bank && k[i].index == index && k[i].lines == lines && k[i].gen == eidos_ui_data_generation() && k[i].text[0] != '\0') {
            return k[i].text;
        }
    }
    i = next;
    next = (next + 1) % 4;
    k[i].bank = bank;
    k[i].index = index;
    k[i].lines = lines;
    k[i].gen = eidos_ui_data_generation();
    (void)ui_bank_text(2, OWN_BANK(bank), (u32)index, k[i].text, (int)sizeof k[i].text, UI_TEXT_LINES, NULL);
    for (s = k[i].text; !lines && *s != '\0'; s++) {
        if (*s == '\n' && s[1] != '-') {        /* a list of points keeps its lines */
            *s = ' ';
        }
    }
    return k[i].text;
}

/* ---- the menu ------------------------------------------------------------- */

enum { GEAR_IR, GEAR_ONLINE, GEAR_WIRELESS, GEAR_RADAR, GEAR_LOG, GEAR_HELP, GEAR_CUSTOMIZE, GEAR_POWER, GEAR_ENTRIES };

static const struct {
    const char *label;
    u32 rgb;
    s8 link;                    /* its bit of CgearLinks.on, -1: it has no state */
    s8 text;                    /* its page of the C-Gear's help, -1: none     */
    u8 command;                 /* CGearWork.command                           */
} k_entry[GEAR_ENTRIES] = {
    { "INFRARED", 0xE0384Au, -1, 15, 1 },     { "ONLINE", 0x2F7FE8u, 1, 16, 6 },     { "WIRELESS", 0xF08A24u, 2, 18, 5 },
    { "SURVEY RADAR", 0xD048F0u, -1, 25, 11 }, { "TAG LOG", 0xF8C028u, -1, 23, 7 },  { "HELP", 0x28A8F8u, -1, -1, 12 },
    { "CUSTOMIZE", 0x90A8F0u, -1, -1, 0 },     { "TURN OFF", 0xA0A0A0u, -1, 28, 13 },
};

static u32 gear_rgb(const u8 *gear, u32 at)
{
    const u32 v = rd16(gear, at);

    return (v & 31u) * 255u / 31u << 16 | (v >> 5 & 31u) * 255u / 31u << 8 | (v >> 10 & 31u) * 255u / 31u;
}

/* Colour `j` of a row (a ring, or the edge). */
static u32 row_rgb(const u8 *gear, int row, int j)
{
    return row == EDGE ? gear_rgb(gear, GEAR_EDGE_RGB + 32u * (u32)j + 2u) : gear_rgb(gear, GEAR_RING_RGB + 18u * (u32)j);
}

/* The buttons' shape `j`, in the C-Gear's colours. */
static const UiImage *shape_picture(const u8 *gear, int j)
{
    static UiSheet shape = { "a/2/8/7", 0, 0, 29, 30 };
    const int theme = rd8(gear, GEAR_THEME) != 0;
    int x, y;

    shape.chr = 19 + theme * 5 + j;
    shape.clr = 14 + theme;
    return ui_cell_picture(&shape, 0, 0, 4096, &x, &y);
}

/* How the C-Gear is set; with the question of its power on its screen (`in` NULL) as it was last seen. */
static void set_fill(UiCgearSet *s, const EidosUiFrame *in)
{
    static UiCgearSet seen;
    static int shape, theme;
    static u8 kept[GEAR_THEME + 1u];
    const u8 *gear = (const u8 *)g_field_cgear_panel;
    int i;

    if (in != NULL && gear != NULL) {
        for (i = 0; i < 5; i++) {
            seen.ring[i] = row_rgb(gear, i, ui_clamp(rd8(gear, GEAR_PANELS + (u32)i), 0, 5));
        }
        seen.edge = row_rgb(gear, EDGE, ui_clamp(rd8(gear, GEAR_PANELS + EDGE), 0, 5));
        shape = ui_clamp(rd8(gear, GEAR_SHAPE), 0, 4);
        theme = rd8(gear, GEAR_THEME);
        seen.there = 1;
    }
    kept[GEAR_THEME] = (u8)theme;
    seen.shape = seen.there ? shape_picture(kept, shape) : NULL;
    *s = seen;
}

static void entries_fill(UiCgearMenu *m, const EidosUiFrame *in, int on)
{
    int i;

    m->board = NULL;
    set_fill(&m->set, in);
    m->gear_on = on;
    m->n = GEAR_ENTRIES;
    for (i = 0; i < GEAR_ENTRIES; i++) {
        UiCgearEntry *e = &m->entry[i];

        e->label = ui_tr(i == GEAR_POWER && !on ? "TURN ON" : k_entry[i].label);
        e->state = "";
        e->on = UI_NO_VALUE;
        e->lit = 0;
        e->off = i == GEAR_IR || (i != GEAR_POWER && !on);      /* off, the game takes its power button alone */
        e->placed = 1;
        e->kind = UI_NO_VALUE;
        e->rgb = k_entry[i].rgb;
        e->picture = i == GEAR_CUSTOMIZE ? gear_picture(in) : NULL;
    }
    m->entry[GEAR_IR].state = ui_tr("Not available");           /* eidos has no infrared link yet */
}

static void menu_fill(UiCgearMenu *m, const EidosUiFrame *in, const CgearLinks *l)
{
    int i;

    entries_fill(m, in, rd8(g_field_cgear_panel, GEAR_ON) != 0);
    for (i = 0; i < GEAR_ENTRIES; i++) {
        if (k_entry[i].link >= 0) {
            m->entry[i].on = l->on >> k_entry[i].link & 1;
            m->entry[i].state = ui_tr(m->entry[i].on ? "On" : "Off");
        }
    }
    m->entry[GEAR_ONLINE].lit = l->online;
    m->entry[GEAR_WIRELESS].lit = l->wireless;
    i = m->cur;
    m->words = i == GEAR_CUSTOMIZE ? ui_tr("Change the place and the color of the buttons.")
             : i >= 0 && i < GEAR_ENTRIES && k_entry[i].text >= 0 ? gear_text(24, k_entry[i].text, 0) : "";
}

/* What a touch of the button sets (C_GEAR_UpdateTouch); the game's next frame does it, with its own sound. */
static void command_run(void *arg)
{
    u8 *gear = (u8 *)g_field_cgear_panel;

    if (gear != NULL && gear_there() && rd32(gear, GEAR_COMMAND) == 0u && ov079_C_GEAR_IsIdle(gear)
        && !ov079_C_GEAR_IsAnyIndicatorShown(gear)) {
        *(u32 *)(void *)(gear + GEAR_COMMAND) = (u32)(uintptr_t)arg;
    }
}

static int menu_press(int entry)
{
    if (entry == GEAR_CUSTOMIZE) {
        return CGEAR_PRESS_PAGE;
    }
    if (k_entry[entry].command != 0) {
        (void)eidos_ui_game_call(command_run, (void *)(uintptr_t)k_entry[entry].command);
    }
    return entry == GEAR_POWER ? CGEAR_PRESS_STAY : CGEAR_PRESS_CLOSE;  /* (the question comes in the menu's place) */
}

const CgearMenuGame g_cgear_menu_game = { gear_there, menu_fill, menu_press, GEAR_ONLINE, GEAR_POWER, -1 };

void field_cgear_plain(EidosUiCtx *c, UiCgearMenu *m)
{
    (void)c; (void)m;           /* cgear_page_on: only a theme with the page opens the menu */
}

/* ---- the page that changes its looks --------------------------------------- */

static UiGear2Page g_dress;
static u32 g_dress_seen, g_dress_opened, g_dress_row_at;
static volatile int g_dress_fresh;      /* drawn a moment ago, for cgear_ui_now, which has no frame of its own */
static int g_drag = -1, g_drag_x, g_drag_y;     /* the button under the pointer, where it is on the C-Gear */

/* What the game does on its own thread; three small numbers in the argument. */
enum { DO_COLOR, DO_SHAPE, DO_CARRY, DO_DROP, DO_PLACE };
#define DO_ARG(what, a, b, c) ((void *)(uintptr_t)((u32)(what) << 24 | (u32)(a) << 16 | (u32)(b) << 8 | (u32)(c)))

static void dress_run(void *arg)
{
    const u32 v = (u32)(uintptr_t)arg, a = v >> 16 & 255u, b = v >> 8 & 255u, d = v & 255u;
    u8 *gear = (u8 *)g_field_cgear_panel;
    u32 place;

    if (gear == NULL || !gear_there()) {
        return;
    }
    switch (v >> 24) {
    case DO_COLOR:
        gear[GEAR_PANELS + a] = (u8)b;
        CGEAR_SAVE_SetPanel(rdp(gear, GEAR_SAVE), a, b);
        if (a == EDGE) {
            ov079_C_GEAR_LoadSkinColors(gear, (int)b);
        } else {
            ov079_C_GEAR_LoadPanelColors(gear, (u8)a, (u8)b);
        }
        break;
    case DO_SHAPE:
        gear[GEAR_SHAPE] = (u8)a;
        CGEAR_SAVE_SetPowerSetting(rdp(gear, GEAR_SAVE), (u8)a);
        ov079_C_GEAR_LoadSkinSprites(gear);
        break;
    case DO_CARRY:
        ov079_C_GEAR_SetMarkerPosition(gear, (int)a, (s16)b, (s16)d);
        break;
    case DO_DROP:
    case DO_PLACE:
        /* as C_GEAR_DragMarker when the stylus is lifted: too far from any free place, it goes back */
        place = v >> 24 == DO_PLACE ? b : ov079_C_GEAR_FindMarkerPosition(gear, (int)a, (u8)b, (u8)d);
        if (place < PLACES) {
            CGEAR_SAVE_SetColor(rdp(gear, GEAR_SAVE), (s32)a, (u8)place);
        } else {
            place = gear[GEAR_PLACES + a];
        }
        ov079_C_GEAR_PlaceMarker(gear, (int)a, (int)place);
        break;
    }
}

static int dress_there(void)
{
    return gear_there() && UI_THEME_PAGE(dress) && rd8(g_field_cgear_panel, GEAR_ON) != 0u && ov079_C_GEAR_LoadPanelColors != NULL
        && ov079_C_GEAR_LoadSkinColors != NULL && ov079_C_GEAR_LoadSkinSprites != NULL && ov079_C_GEAR_FindMarkerPosition != NULL
        && ov079_C_GEAR_PlaceMarker != NULL && ov079_C_GEAR_SetMarkerPosition != NULL && CGEAR_SAVE_SetPanel != NULL
        && CGEAR_SAVE_SetColor != NULL && CGEAR_SAVE_SetPowerSetting != NULL && &bw_dsref_ov079_gCGearMarkerPlaces != NULL
        && bw_dsref_ov079_gCGearMarkerPlaces != NULL;
}

static int place_of(const u8 *gear, int button)
{
    return rd8(gear, GEAR_PLACES + (u32)button) % PLACES;
}

static void dress_fill(EidosUiCtx *c, const EidosUiFrame *in)
{
    static const char *const k_label[UI_GEAR2_ROWS] = { "Ring 1", "Ring 2", "Ring 3", "Ring 4", "Ring 5", "Edge", "Buttons" };
    static char clock[8];
    const u8 *gear = (const u8 *)g_field_cgear_panel;
    UiGear2Page *m = &g_dress;
    int i, j;

    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_dress_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, ui_tr("CUSTOMIZE"), ui_tr("C-Gear"), clock, (int)sizeof clock);
    m->gear = gear_picture(in);
    for (i = 0; i < UI_GEAR2_BUTTONS; i++) {
        const u8 *at = bw_dsref_ov079_gCGearMarkerPlaces[place_of(gear, i)];

        m->button_x[i] = i == g_drag ? g_drag_x : at[0];
        m->button_y[i] = i == g_drag ? g_drag_y : at[1];
    }
    for (i = 0; i < UI_GEAR2_ROWS; i++) {
        UiGear2Row *r = &m->row[i];

        r->label = ui_tr(k_label[i]);
        r->n = i == SHAPES ? 5 : 6;
        r->set = i == SHAPES ? rd8(gear, GEAR_SHAPE) : rd8(gear, GEAR_PANELS + (u32)i);
        for (j = 0; j < r->n; j++) {
            r->picture[j] = NULL;
            if (i == SHAPES) {
                r->picture[j] = shape_picture(gear, j);
            } else {
                r->rgb[j] = row_rgb(gear, i, j);
            }
        }
    }
    m->cur_age = in->frame - g_dress_row_at;
    g_dress_fresh = 3;
    m->hints.right = "";
    if (m->held >= 0) {
        m->hints.hint[0].key = "A";
        m->hints.hint[0].what = ui_tr("Done");
        m->hints.hint[1].key = "X";
        m->hints.hint[1].what = ui_tr("Next button");
        m->hints.hint[2].key = "Arrows";
        m->hints.hint[2].what = ui_tr("Move");
        m->hints.n = 3;
    } else {
        m->hints.hint[0].key = m->across ? "Up Down" : "Left Right";
        m->hints.hint[0].what = ui_tr("Change");
        m->hints.hint[1].key = "X";
        m->hints.hint[1].what = ui_tr("Move buttons");
        m->hints.hint[2].key = "B";
        m->hints.hint[2].what = ui_tr("Back");
        m->hints.n = 3;
    }
}

/* For the speech (spoken.h): the menu, or the row of the page above. */
void cgear_ui_now(CgearUiNow *out)
{
    const UiGear2Page *m = &g_dress;

    memset(out, 0, sizeof *out);
    out->name = out->state = out->words = "";
    if (!gear_there() || cgear_menu_now(out) || g_dress_fresh <= 0) {
        return;
    }
    g_dress_fresh--;
    out->kind = CGEAR_UI_ROWS;
    out->n = UI_GEAR2_ROWS;
    if (m->held >= 0) {
        static const u8 k_which[UI_GEAR2_BUTTONS] = { GEAR_IR, GEAR_WIRELESS, GEAR_ONLINE };     /* gCGearMarkerCommands */
        static char held[96];

        snprintf(held, sizeof held, "%s, %s", ui_tr("Move buttons"), ui_tr(k_entry[k_which[m->held]].label));
        out->cur = UI_GEAR2_ROWS + m->held;
        out->name = held;
        out->col = place_of((const u8 *)g_field_cgear_panel, m->held);
        out->row = PLACES;
    } else {
        out->cur = m->cur;
        out->name = m->row[m->cur].label;
        out->col = m->row[m->cur].set;
        out->row = m->row[m->cur].n;
    }
}

static void dress_row(int row, const EidosUiFrame *in)
{
    if (row != g_dress.cur) {
        g_dress.cur = row;
        g_dress_row_at = in->frame;
    }
}

static void dress_set(int row, int to)
{
    const UiGear2Row *r = &g_dress.row[row];

    if (to != r->set && eidos_ui_game_call(dress_run, row == SHAPES ? DO_ARG(DO_SHAPE, to, 0, 0) : DO_ARG(DO_COLOR, row, to, 0))) {
        eidos_ui_sound(SE_CHANGE);
    }
}

/* The arrows take the held button to the nearest place that way that is free (C_GEAR_IsMarkerNear: 40 dots). */
static void held_step(int dx, int dy)
{
    const u8 *gear = (const u8 *)g_field_cgear_panel;
    const u8 (*at)[3] = bw_dsref_ov079_gCGearMarkerPlaces;
    const int held = g_dress.held, now = place_of(gear, held);
    int i, j, best = -1, least = 0x7FFFFFFF;

    for (i = 0; i < PLACES; i++) {
        const int x = at[i][0] - at[now][0], y = at[i][1] - at[now][1];
        const int along = x * dx + y * dy, aside = dx != 0 ? (y < 0 ? -y : y) : x < 0 ? -x : x;
        int free_ = i != now && along > 0 && aside <= along;

        for (j = 0; free_ && j < UI_GEAR2_BUTTONS; j++) {
            const int o = place_of(gear, j), u = at[i][0] - at[o][0], v = at[i][1] - at[o][1];

            free_ = j == held || u * u + v * v > 40 * 40;
        }
        if (free_ && along * along + 3 * aside * aside < least) {
            least = along * along + 3 * aside * aside;
            best = i;
        }
    }
    if (best >= 0 && eidos_ui_game_call(dress_run, DO_ARG(DO_PLACE, held, best, 0))) {
        eidos_ui_sound(SE_MOVE);
    }
}

/* A button follows the pointer, as it follows the stylus on the DS. */
static void dress_drag(void)
{
    const EidosUiRect *g = &g_dress.gear_spot.r;
    int x, y, pressed, released, i;
    const int down = eidos_ui_pointer(&x, &y, &pressed, &released);

    for (i = 0; i < UI_GEAR2_ROWS && pressed; i++) {
        pressed = (ui_spot_hit(&g_dress.row[i].spot) & EIDOS_UI_HOVER) == 0;       /* the paper lies over the C-Gear */
    }
    if (pressed && g_drag < 0) {
        for (i = 0; i < UI_GEAR2_BUTTONS; i++) {
            const EidosUiRect *b = &g_dress.button_spot[i].r;

            if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) {
                g_drag = g_dress.held = i;
            }
        }
    }
    if (g_drag < 0 || g->w <= 0 || g->h <= 0) {
        return;
    }
    if (down || released) {
        g_drag_x = ui_clamp((x - g->x) * 256 / g->w, 0, 255);
        g_drag_y = ui_clamp((y - g->y) * 192 / g->h, 0, 191);
        (void)eidos_ui_game_call(dress_run, DO_ARG(down ? DO_CARRY : DO_DROP, g_drag, g_drag_x, g_drag_y));
    }
    if (!down) {
        g_drag = g_dress.held = -1;
        eidos_ui_sound(SE_CHANGE);
    }
}

int cgear_page_custom(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    UiGear2Page *m = &g_dress;
    int i, j, dx, dy, hint;
    u32 k;

    if (!dress_there()) {
        return 1;
    }
    if (in->frame - g_dress_seen > 2u) {
        g_dress_opened = in->frame;
        memset(m, 0, sizeof *m);
        m->held = g_drag = -1;
    }
    g_dress_seen = in->frame;
    view->blur = 1;
    view->sharp = 1;
    eidos_ui_take_keys(BW_KEY_GAME);
    k = in->frame == g_dress_opened ? 0 : eidos_ui_keys_pressed();
    if (in->frame != g_dress_opened) {
        dress_drag();
        for (i = 0; i < UI_GEAR2_ROWS && g_drag < 0; i++) {
            for (j = 0; j < m->row[i].n; j++) {
                if (ui_spot_hit(&m->row[i].choice[j]) & EIDOS_UI_CLICK) {
                    dress_row(i, in);
                    dress_set(i, j);
                }
            }
            if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
                m->held = -1;
                dress_row(i, in);
            }
        }
    }
    if (ui_key_arrow(k, &dx, &dy) && g_drag < 0) {
        if (m->held >= 0) {
            held_step(dx, dy);
        } else if ((m->across ? dx : dy) != 0) {
            dress_row((m->cur + (m->across ? dx : dy) + UI_GEAR2_ROWS) % UI_GEAR2_ROWS, in);
            eidos_ui_sound(SE_MOVE);
        } else {
            dress_set(m->cur, (m->row[m->cur].set + (m->across ? dy : dx) + m->row[m->cur].n) % m->row[m->cur].n);
        }
    }
    for (i = 0; i < UI_GEAR2_ROWS; i++) {
        memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
        memset(m->row[i].choice, 0, sizeof m->row[i].choice);
    }
    memset(m->button_spot, 0, sizeof m->button_spot);
    memset(&m->gear_spot, 0, sizeof m->gear_spot);
    dress_fill(c, in);
    ui_theme_pages()->dress(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if ((k & BW_KEY_X) || hint == 1) {
        m->held = (m->held + 1) % UI_GEAR2_BUTTONS;
        eidos_ui_sound(SE_MOVE);
    } else if (m->held >= 0) {
        if ((k & (BW_KEY_A | BW_KEY_B)) || hint == 0 || (g_drag < 0 && field_right_click(in))) {
            m->held = -1;
            eidos_ui_sound(0x54C);
        }
    } else if ((k & BW_KEY_B) || hint == 2 || field_right_click(in)) {
        eidos_ui_sound(0x551);
        return 1;
    }
    return 0;
}

/* ---- its power ------------------------------------------------------------- */

/*
 * The question before the C-Gear goes on or off (ov088 c_gear_power_onoff.c),
 * in the menu's place.  The game waits for a touch of its own YES or NO, and
 * after a YES for one on its message.
 *
 * CGearPowerOnOffWork: taskMenu 0x44, scene 0x48 (0 on, 1 off, 2 the DS's
 * own setting forbids it), step 0x4A.
 */
static UiCgearMenu g_power;

extern int GAMESYSTEM_IsAlwaysNetFlagSet(void *gameSystem) __attribute__((weak));

int field_power_want(void)
{
    if (!UI_THEME_PAGE(cgear)) {
        return 0;
    }
    ui_page_want_narrow(UI_LARGE_CGEAR);
    return 1;
}

int field_power_card(EidosUiCtx *c, const FieldNow *f)
{
    static u32 seen, opened, cur_at, frame;
    UiCgearMenu *m = &g_power;
    const u8 *w = f->panel;
    const void *menu;
    int scene, i, hint, pick = -1, dx, dy, n;
    u32 k;

    if (w == NULL || !UI_THEME_PAGE(cgear)) {
        return 0;
    }
    menu = rdp(w, 0x44);
    scene = rd16(w, 0x48);
    n = ui_taskmenu_count(menu);
    frame = eidos_ui_frame_in()->frame;
    if (frame - seen > 2u) {
        opened = frame;
        memset(m, 0, sizeof *m);
        m->cur = GEAR_POWER;
    }
    seen = frame;
    for (i = 0; i < m->ask.n && frame != opened; i++) {
        const int st = ui_spot_hit(&m->ask.spot[i]);

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() && i != m->ask.cur) {
            m->ask.cur = i;
            cur_at = frame;
        }
        pick = st & EIDOS_UI_CLICK ? i : pick;
    }
    ui_page_in(c, eidos_ui_frame_in(), &m->in);
    m->in.age = 600;            /* it stands where the menu stood */
    m->in.closing = UI_NEVER;
    entries_fill(m, NULL, scene == 1 || (scene == 2 && GAMESYSTEM_IsAlwaysNetFlagSet != NULL && GAMESYSTEM_IsAlwaysNetFlagSet(f->gs) == 1));
    m->at_lit = 1;
    m->words = "";
    m->warning = "";
    if (scene == 2) {
        m->question = gear_text(25, 4, 0);
    } else if (n == 0 && scene == 0 && rd16(w, 0x4A) >= 3u) {
        m->question = gear_text(25, 1, 0);
    } else {
        m->question = gear_text(25, scene == 1 ? 2 : 0, 0);
        m->warning = scene == 0 ? gear_text(25, 3, 1) : "";
    }
    m->ask.n = m->ask.total = n;
    m->ask.label[0] = gear_text(25, 5, 0);
    m->ask.label[1] = gear_text(25, 6, 0);
    m->ask.longest = m->ask.label[0];
    m->ask.cur = ui_clamp(m->ask.cur, 0, n > 0 ? n - 1 : 0);
    m->ask.cur_age = frame - cur_at;
    m->ask.press_age = UI_NEVER;
    eidos_ui_take_keys(UI_KEY_ARROWS | BW_KEY_A | BW_KEY_B);
    k = frame == opened ? 0 : eidos_ui_keys_pressed();
    if (n > 0 && ui_key_arrow(k, &dx, &dy)) {
        m->ask.cur = (m->ask.cur + 1) % n;
        cur_at = frame;
        eidos_ui_sound(SE_MOVE);
    }
    m->hints.right = "";
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = ui_tr(n > 0 ? "Choose" : "Next");
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = ui_tr("Back");
    m->hints.hint[2].key = "Arrows";
    m->hints.hint[2].what = ui_tr("Move");
    m->hints.n = n > 0 ? 3 : 1;
    ui_theme_pages()->cgear(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if (n > 0) {
        pick = (k & BW_KEY_A) || hint == 0 ? m->ask.cur : (k & BW_KEY_B) || hint == 1 ? n - 1 : pick;
        if (pick >= 0) {
            ui_taskmenu_tap(menu, pick);
        }
    } else if ((k & (BW_KEY_A | BW_KEY_B)) || hint == 0 || (eidos_ui_hit(ui_rect(0, 0, c->canvas->w, c->canvas->h)) & EIDOS_UI_CLICK)) {
        eidos_ui_tap(128, 96, 2);
    }
    return 1;
}

void cgear_page_reset(void)
{
    cgear_menu_reset();
    g_drag = -1;
}

void cgear_page_want(void)
{
    if (g_field_show_cgear == 0 && !cgear_menu_going()) {
        return;
    }
    if (g_field_show_cgear == 2) {
        ui_page_want_large(UI_LARGE_CGEAR);
    } else {
        ui_page_want_narrow(UI_LARGE_CGEAR);
    }
    if (ui_theme_pages() != NULL && ui_theme_pages()->cgear != NULL && ui_theme_pages()->cgear_fine) {
        eidos_ui_want_fine();
    }
}

/* The older themes' pages draw the board with these: there is none here (UiCgearMenu.board is NULL). */
void ui_not_bound(const char *what);

void ui_cgear_cell(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, int k, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)k; (void)a;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_cell_half(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, u32 tint, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)tint; (void)a;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_board_half(EidosUiCtx *c, const UiCgearBoard *b, int x, int y, u32 dark)
{
    (void)c; (void)b; (void)x; (void)y; (void)dark;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_board_large(EidosUiCtx *c, UiCgearCustom *m, int x, int y, u32 rim, int right)
{
    (void)c; (void)m; (void)x; (void)y; (void)rim; (void)right;
    ui_not_bound("the C-Gear's board");
}

/* The C-Gear switched on for the first time: the sheet unfolds, shows the
 * game's own start-up (C_GEAR_FlashPanels, C_GEAR_OpenPanels) and folds with
 * its end (field_run) or when a text comes up. */
void field_cgear_intro_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int bh)
{
    const int reach = c->canvas->h - bh;
    EidosUiRect saved;
    int open;

    if (g_field_intro_fold == 0 && g_field_text_up) {
        g_field_intro_fold = INTRO_UNFOLD;
        g_field_intro_done = 1;
    }
    open = g_field_intro_fold > 0 ? g_field_intro_fold : ++g_field_intro_shown;
    open = open < INTRO_UNFOLD ? open * reach / INTRO_UNFOLD : reach;
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, bh, cw, open);
    (void)field_lower_sheet(c, in, cw, c->canvas->h, bh);
    ui_pop(c, 0, 0, &saved);
}
