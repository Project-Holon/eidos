/*
 * engine/ui/recipe_starter.c -- the one-screen recipe for the starter
 * choice (overlay 223, psel: the gift box in the player's room).
 *
 * The DS splits the scene: the lower screen is the open case with the
 * three Poke Balls ("Choose a Pokemon."), then the close-up of the ball
 * picked with YES / NO; the upper screen is the stage, the three Pokemon as
 * silhouettes, the one picked lit by a spotlight with its caption ("The
 * Fire-type Pokemon Tepig").  Here the lower screen's 3D fills the window,
 * as the scene the player acts on, and the kit draws the rest: the message
 * in the middle, and in the close-up the Pokedex's
 * picture box at the left (the picked Pokemon's front sprite in its idle
 * loop, its name and its type) and YES / NO at the right.  Before the case
 * opens, the closed box under the game's own prompt; a click answers it.
 *
 * The game keeps all the logic (src/game/ov223/psel_graphic.c,
 * PSEL_GRAPHIC_Main).  What is shown is read from its work (PselWork,
 * src/game/ov223/psel_types.h); a click becomes the touch the game tests
 * for (the balls are circles of the hit table d_021BC75C, the YES / NO
 * menu sits at character column 23 to 31, rows 11 to 16).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "game_state.h"
#include "ui.h"
#include "kit.h"
#include "ui_lang.h"
#include "choice_list.h"
#include "theme.h"
#include "textbox.h"
#include "input.h"
#include "dsmem.h"
#include "theme_pages.h"

#if defined(__GNUC__) || defined(__clang__)
#define PS_WEAK __attribute__((weak))
#else
#define PS_WEAK
#endif

/* The recipes read the game's structs at the DS layout: 32-bit pointers. */
#if UINTPTR_MAX == 0xFFFFFFFFu
#define PS_GAME 1
#else
#define PS_GAME 0
#endif

#define CUT_DEF         (UI_CUT_TL | UI_CUT_BR)
#define PSEL_OVERLAY    223

/* PSEL_Main's states */
#define PSEL_ST_PROMPT  4               /* the closed box, under a prompt    */
#define PSEL_ST_CHOICE  9               /* PSEL_GRAPHIC_Main                 */
#define PSEL_ST_LEAVES  10              /* the fade out                      */

/* PselWork (src/game/ov223/psel_types.h) */
#define PW_HEAP         0x00u           /* u16                               */
#define PW_SUBSTATE     0x0Cu           /* PSEL_GRAPHIC_Main's state         */
#define PW_SELECTED     0x228u          /* the ball picked, 4 for none       */
#define PW_STRBUF       0x258u          /* the lower screen's message        */
#define PW_TASKMENU     0x264u          /* the YES / NO menu                 */

extern int bw_overlay_is_loaded(u32 id) PS_WEAK;
extern void *bw_dsref_ov223_d_021BC710 PS_WEAK;     /* the three species */
extern void *bw_dsref_ov223_d_021BC730 PS_WEAK;     /* their captions' message numbers */
extern u8   APP_TASKMENU_GetCursorPos(const void *menu) PS_WEAK;
extern void STRBUF_ToChars(void *strbuf, u16 *out, u32 max) PS_WEAK;

static int g_last_sub = -1;            /* the game's state last frame      */

/* The balls on the lower screen: the circles of the game's hit table. */
static const int g_ball_x[3] = { 66, 128, 189 };
static const int g_ball_y[3] = { 96, 66, 96 };
#define BALL_R          32

static int debug_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_STARTER_LOG") != NULL;
    }
    return on;
}

static int starter_match(void)
{
    return bw_overlay_is_loaded != NULL && bw_overlay_is_loaded(PSEL_OVERLAY);
}

/* The work of the starter choice: the proc on top of the game system's
 * stack (GameSystem procSys 0x08; ProcSys current 0x08; Proc overlayId
 * 0x04, seq 0x08, subSeq 0x0C, work 0x14), past its init.  *outer is
 * PSEL_Main's state: 9 while PSEL_GRAPHIC_Main runs the choice. */
static void *psel_work(int *outer)
{
    void *gs, *ps, *cur;

    if (!PS_GAME || ui_game_system() == NULL) {
        return NULL;
    }
    gs = ui_game_system();
    ps = gs != NULL ? rdp(gs, 0x08) : NULL;
    cur = ps != NULL ? rdp(ps, 0x08) : NULL;
    if (cur == NULL || rd32(cur, 0x04) != PSEL_OVERLAY || rd32(cur, 0x08) < 2u) {
        return NULL;
    }
    *outer = (int)rd32(cur, 0x0C);
    return rdp(cur, 0x14);
}

static int species_of(int ball)
{
    static const int dflt[3] = { 495, 498, 501 };

    if (&bw_dsref_ov223_d_021BC710 != NULL && bw_dsref_ov223_d_021BC710 != NULL) {
        return ((const u16 *)bw_dsref_ov223_d_021BC710)[ball];
    }
    return dflt[ball];
}

/* The game's message as one line of UTF-8 (the kit wraps by itself). */
static void strbuf_text(void *sb, char *out, int cap)
{
    (void)ui_strbuf_utf8(sb, out, cap, 0);
}

/* A string of the game's own message bank for this scene (PselWork
 * msgBank 0x234), cached: the bank is the game's, so a mod's text shows. */
#define PW_MSGBANK      0x234u
#define MSG_YES         22              /* YES, then NO                      */

extern void *MSGDATA_AllocString(void *bank, u32 index) PS_WEAK;
extern void  STRBUF_Delete(void *strbuf) PS_WEAK;
extern void *bw_starter_caption(void *bank, u32 line, u32 species, u32 heap) PS_WEAK;   /* sdk/starter_caption.h */

static char g_text[2][128];
static int  g_text_ok[2];

static const char *game_text(void *w, u32 index, const char *fallback)
{
    int slot = (int)index - MSG_YES;

    if (slot < 0 || slot > 1) {
        return ui_tr(fallback);
    }
    if (!g_text_ok[slot] && MSGDATA_AllocString != NULL && STRBUF_Delete != NULL
        && rdp(w, PW_MSGBANK) != NULL) {
        void *sb = MSGDATA_AllocString(rdp(w, PW_MSGBANK), index);

        if (sb != NULL) {
            strbuf_text(sb, g_text[slot], (int)sizeof g_text[slot]);
            STRBUF_Delete(sb);
            g_text_ok[slot] = 1;
        }
    }
    return g_text_ok[slot] && g_text[slot][0] != '\0' ? g_text[slot] : fallback;
}

/* The picked Pokemon: its front sprite, playing the idle loop the game
 * plays (ui_mon_front_anim).  The box is sized and the sprite placed from
 * the loop's first frame, so the loop moves about a fixed point instead of
 * being refitted each frame. */

static int g_pic_species = -1;          /* the sprite on show                */
static u32 g_pic_start;                 /* the frame its loop started        */
static int g_pic_w, g_pic_h;            /* the first frame's size            */
static int g_pic_ox, g_pic_oy;          /* and its origin                    */

static u32 scale_rgb(u32 rgb, int num, int den)
{
    return (((rgb >> 16 & 255u) * (u32)num / (u32)den) << 16)
         | (((rgb >> 8 & 255u) * (u32)num / (u32)den) << 8)
         | ((rgb & 255u) * (u32)num / (u32)den);
}

/* The colour behind the picked Pokemon: its first type's, so a mod's changed
 * type and a type a mod adds (types.txt's color) show here too. */
static u32 stage_rgb(int species)
{
    int t1, t2;

    ui_species_types(species, &t1, &t2);
    return ui_type_color(t1) & 0xFFFFFFu;
}

static int sprite_first(int species, u32 frame)
{
    const UiImage *im;

    if (species == g_pic_species) {
        return 1;
    }
    im = ui_mon_front_anim((u16)species, 0, 0, &g_pic_ox, &g_pic_oy);
    if (im == NULL) {
        return 0;
    }
    g_pic_species = species;
    g_pic_start = frame;
    {
        /* the drawn pixels, not the canvas (it has a margin, and empty
         * space where a part moves later in the loop) */
        int x, y, x0 = im->w, y0 = im->h, x1 = -1, y1 = -1;

        for (y = 0; y < im->h; y++) {
            for (x = 0; x < im->w; x++) {
                if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4 + 3] != 0) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
        }
        if (x1 < x0) {
            x0 = y0 = 0;
            x1 = im->w - 1;
            y1 = im->h - 1;
        }
        g_pic_w = x1 - x0 + 1;
        g_pic_h = y1 - y0 + 1;
        g_pic_ox -= x0;
        g_pic_oy -= y0;
    }
    return 1;
}

/* The sprite with its first frame's bottom centre at (cx, by). */
static void sprite_draw(EidosUiCtx *c, int species, u32 frame, int cx, int by)
{
    const UiImage *im;
    int ox, oy;

    im = ui_mon_front_anim((u16)species, 0, frame - g_pic_start, &ox, &oy);
    if (im != NULL) {
        ui_image(c, cx - (g_pic_w / 2 - g_pic_ox + ox), by - (g_pic_h - g_pic_oy + oy), im, 1);
    }
}

/* The Pokedex's picture box, smaller, in the colour of the Pokemon's type: the
 * shadow and the Pokemon, then a strip with its name and type.  Its left
 * edge at x, its bottom at `bottom`. */
#define BOX_W   124             /* at least; the message keeps this clear   */
#define BOX_GAP 8

static void picture_box(EidosUiCtx *c, u32 frame, int species, int x, int bottom)
{
    char name[64];
    int t1, t2, w, h, pw, ph, cx, by, y, tags, low = 0, themed = 0, light = 0;
    u32 edge, shade, fill;

    if (!sprite_first(species, frame)) {
        return;
    }
    pw = g_pic_w;
    ph = g_pic_h;
    edge = stage_rgb(species);
    shade = scale_rgb(edge, 1, 2);
    fill = scale_rgb(edge, 1, 8);
    w = (pw + 12 > BOX_W ? pw + 12 : BOX_W);
    name[0] = '\0';
    (void)ui_species_name(species, name, (int)sizeof name);
    ui_species_types(species, &t1, &t2);
    tags = t1 == UI_TYPE_UNKNOWN ? 0 : t2 != t1 ? 100 : 48;
    if (tags > 0 && 8 + ui_text_w(name, UI_FONT_LARGE) + 6 + tags + 8 > w) {
        low = 16;                       /* no room beside the name: the types on a row of their own */
    }
    h = 6 + ph + 6 + 26 + low;
    y = bottom - h;
    cx = x + w / 2;
    by = y + 6 + ph;
    {
        UiPart box = { { x, y, w, h }, 0, 0, 0, 0 };

        themed = ui_part(c, "starter-pic", &box);
        light = themed && box.light;
        if (themed) {
            by += box.r.y - y;          /* the theme may stand it higher */
            y = box.r.y;
        }
    }
    if (!themed) {
        ui_panel(c, x, y, w, h, CUT_DEF, 6, fill, edge, 255);
    }
    /* the ground under the Pokemon: its type's colour, pale on a light box */
    ui_ellipse(c, cx - pw * 3 / 8, by - 11, pw * 3 / 4, 14, light ? UI_RAW(0xC8C8D0u) : shade, UI_NONE, 255);
    ui_ellipse(c, cx - pw * 5 / 16, by - 8, pw * 5 / 8, 9, light ? UI_RAW(0xB0B0BCu) : scale_rgb(edge, 1, 4), UI_NONE, 255);
    sprite_draw(c, species, frame, cx, by);
    if (!themed) {
        ui_fill(c, x + 6, y + h - 28 - low, w - 12, 1, shade, 255);
    }
    if (name[0] != '\0') {
        if (themed) {
            ui_text(c, x + 8, y + h - 24 - low + ui_text_y(20, UI_FONT_LARGE), name, UI_RAW(light ? 0x202020u : 0xF8F8F8u),
                    (s32)UI_RAW(light ? 0xC4C4C4u : 0x0C0C0Cu), UI_FONT_LARGE, 1);
        } else
        ui_text(c, x + 8, y + h - 24 - low + ui_text_y(20, UI_FONT_LARGE), name, UI_WHITE, UI_EDGE,
                UI_FONT_LARGE, 1);
    }
    if (tags > 0) {
        int tx = x + w - 8 - 48;

        if (t2 != t1) {
            ui_type_tag(c, tx, y + h - 22, 48, t2);
            tx -= 52;
        }
        ui_type_tag(c, tx, y + h - 22, 48, t1);
    }
}

/* The game's caption for a ball's Pokemon, with the type of the Pokemon that
 * is there (sdk/starter_caption.h) and its name in the place of the text's
 * tag: "The Fire-type Pokemon" and "Tepig", in Italian "Contiene Tepig," and
 * "un Pokemon di tipo Fuoco!".  The bits say which lines hold the name; 0:
 * there is no text. */
#define NAME_IN_1       1
#define NAME_IN_2       2
#define TAG_SPECIES     0x0101u

static int caption_lines(const void *w, int ball, char line[2][128])
{
    char name[64];
    u16 u[128];
    int i, k, at = 0, n = 0, held = 0, species = species_of(ball);
    void *sb;

    line[0][0] = line[1][0] = '\0';
    if (&bw_dsref_ov223_d_021BC730 == NULL || bw_dsref_ov223_d_021BC730 == NULL || bw_starter_caption == NULL
        || STRBUF_Delete == NULL || STRBUF_ToChars == NULL || rdp(w, PW_MSGBANK) == NULL) {
        return 0;
    }
    sb = bw_starter_caption(rdp(w, PW_MSGBANK), ((const u32 *)bw_dsref_ov223_d_021BC730)[ball], (u32)species,
                            rd16(w, PW_HEAP));
    if (sb == NULL) {
        return 0;
    }
    name[0] = '\0';
    (void)ui_species_name(species, name, (int)sizeof name);
    memset(u, 0xFF, sizeof u);
    STRBUF_ToChars(sb, u, 127);
    STRBUF_Delete(sb);
    u[127] = 0xFFFFu;
    for (i = 0; i < 127 && u[i] != 0xFFFFu && n < 2; i++) {
        if (u[i] == 0xFFFEu) {
            n++;
            at = 0;
        } else if (u[i] == 0xF000u) {
            /* a tag: its code, its count of arguments, the arguments */
            if (i + 2 >= 127) {
                break;
            }
            if (u[i + 1] == TAG_SPECIES) {
                for (k = 0; name[k] != '\0' && at < 127; k++) {
                    line[n][at++] = name[k];
                }
                line[n][at] = '\0';
                held |= n == 0 ? NAME_IN_1 : NAME_IN_2;
            }
            i += 2 + u[i + 2];
        } else if (at > 0 || u[i] != ' ') {     /* (some languages' lines open with a blank) */
            at = ui_utf8_put(line[n], at, 128, u[i]);
            line[n][at] = '\0';
        }
    }
    for (n = 0; n < 2; n++) {
        for (k = (int)strlen(line[n]); k > 0 && line[n][k - 1] == ' '; k--) {
            line[n][k - 1] = '\0';
        }
    }
    return line[0][0] != '\0' ? held : 0;
}

/* One line for the whole sentence (Spanish): in two at the blank that leaves
 * the shorter pair. */
static void caption_fold(char line[2][128])
{
    char left[128];
    int k, best = 0, wide = 0;

    if (line[0][0] == '\0' || line[1][0] != '\0') {
        return;
    }
    for (k = 1; line[0][k] != '\0'; k++) {
        int a, b;

        if (line[0][k] != ' ') {
            continue;
        }
        memcpy(left, line[0], (size_t)k);
        left[k] = '\0';
        a = ui_text_w(left, UI_FONT_LARGE);
        b = ui_text_w(line[0] + k + 1, UI_FONT_LARGE);
        a = a > b ? a : b;
        if (best == 0 || a < wide) {
            best = k;
            wide = a;
        }
    }
    if (best > 0) {
        memcpy(line[1], line[0] + best + 1, strlen(line[0] + best + 1) + 1);
        line[0][best] = '\0';
    }
}

int ui_starter_type_line(const void *w, int ball, char *out, int cap)
{
    char line[2][128];
    int held = caption_lines(w, ball, line);

    /* only a line that says the type and nothing else */
    snprintf(out, (size_t)cap, "%s", (held & NAME_IN_1) || !(held & NAME_IN_2) ? "" : line[0]);
    return (int)strlen(out);
}

/* A theme's stage for the picked Pokemon (UiThemeOps.starter_stage): the
 * theme draws the ground and says where the Pokemon stands and how large;
 * then its caption (starter_caption).  0: the theme has none. */
static int themed_stage(EidosUiCtx *c, void *w, u32 frame, int ball)
{
    static int line_ball = -1, line_species;
    static char line[2][128];
    char name[64];
    const UiImage *im;
    int species = species_of(ball), t2, k, ox, oy;
    const UiThemeOps *t = ui_theme_active();
    UiStarterStage st;

    if (t->starter_stage == NULL || !sprite_first(species, frame)) {
        return 0;
    }
    memset(&st, 0, sizeof st);
    ui_species_types(species, &st.type, &t2);
    st.rgb = stage_rgb(species);
    st.pic_w = g_pic_w;                 /* (the theme picks its scale) */
    st.pic_h = g_pic_h;
    t->starter_stage(c, &st);
    k = ui_clamp(st.scale, 1, 4);
    im = ui_mon_front_anim((u16)species, 0, frame - g_pic_start, &ox, &oy);
    if (im != NULL) {
        ui_image(c, st.x - k * (g_pic_w / 2 - g_pic_ox + ox), st.foot - k * (g_pic_h - g_pic_oy + oy), im, k);
    }
    if (line_ball != ball || line_species != species) {
        (void)caption_lines(w, ball, line);
        caption_fold(line);
        line_ball = line[0][0] != '\0' ? ball : -1;
        line_species = species;
        if (debug_on()) {
            fprintf(stderr, "starter: caption ball %d table %p lines '%s' '%s'\n", ball,
                    &bw_dsref_ov223_d_021BC730 != NULL ? bw_dsref_ov223_d_021BC730 : NULL, line[0], line[1]);
        }
    }
    name[0] = '\0';
    (void)ui_species_name(species, name, (int)sizeof name);
    t->starter_caption(c, line[0], line[1], name);
    return 1;
}

/* The message, wrapped to `w`, its bottom at `bottom` (the game's longer
 * lines take two or three rows). */
typedef struct MsgLines { EidosUiCtx *c; int x, y, n; } MsgLines;

static void msg_line(void *user, const char *s, int len)
{
    MsgLines *m = (MsgLines *)user;
    char line[160];

    if (len > (int)sizeof line - 1) {
        len = (int)sizeof line - 1;
    }
    memcpy(line, s, (size_t)len);
    line[len] = 0;
    ui_text(m->c, m->x, m->y + m->n * 15, line, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    m->n++;
}

static void message_box(EidosUiCtx *c, int x, int bottom, int w, const char *text)
{
    int lines = ui_wrap(text, w - 20, UI_FONT_LARGE, NULL, NULL);
    int h = 14 + 15 * (lines > 0 ? lines : 1);   /* as ui_dialog, without its buttons */
    MsgLines m;

    if (ui_theme_active_has_frame()) {
        ui_textbox_frame(c, UI_TEXTBOX_SYSTEM | 16, x, bottom - h, w, h);     /* the theme's message box */
    } else {
        ui_panel(c, x, bottom - h, w, h, CUT_DEF, 6, UI_BODY, UI_EDGE, 215);
    }
    m.c = c;
    m.x = x + 10;
    m.y = bottom - h + 7;
    m.n = 0;
    ui_wrap(text, w - 20, UI_FONT_LARGE, msg_line, &m);
}

/* The choice as a theme's page (pages/opening.h): the case stays in view and
 * moves out from under what the page covers. */
static void first_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *w, int sub, int sel)
{
    static UiFirstPage m;
    static char names[3][64], lines[3][128], clock[16], msg[256];
    char two[2][128];
    static int read[3], was_stage, was_cur, was_ask;
    static u32 seen, stage_at, cur_at, ask_at;
    const float s = (float)c->canvas->h / 192.0f;
    const int fresh = in->frame - seen > 2u, menu = sub == 11;
    void *tm = rdp(w, PW_TASKMENU);
    float ox;
    int i, ask = -1, hint;

    seen = in->frame;
    if (fresh) {
        memset(&m, 0, sizeof m);
        read[0] = read[1] = read[2] = 0;
        was_stage = was_cur = was_ask = -2;
    }
    ui_page_in(c, in, &m.in);
    m.stage = sub < 2 ? UI_FIRST_COMES : menu ? UI_FIRST_SURE : UI_FIRST_CASE;
    m.cur = sub >= 2 && sel >= 0 && sel <= 2 ? sel : -1;
    if (m.stage != was_stage) {
        was_stage = m.stage;
        stage_at = in->frame;
    }
    if (m.cur != was_cur) {
        was_cur = m.cur;
        cur_at = in->frame;
    }
    m.stage_age = in->frame - stage_at;
    m.cur_age = in->frame - cur_at;
    ui_page_top(&m.top, ui_tr("CHOOSE A POK\xC3\x89MON"), "", clock, (int)sizeof clock);
    m.n = 3;
    ox = ((float)c->canvas->w - 256.0f * s) / 2.0f + (float)(m.room / 2);
    for (i = 0; i < 3; i++) {
        const int species = species_of(i), r = (int)((float)BALL_R * s);
        int t2;

        if (read[i] != species) {
            names[i][0] = '\0';
            (void)ui_species_name(species, names[i], (int)sizeof names[i]);
            (void)caption_lines(w, i, two);
            snprintf(lines[i], sizeof lines[i], "%s", two[0]);
            read[i] = lines[i][0] != '\0' ? species : 0;
        }
        m.choice[i].mon = (UiPageMon){ .name = names[i], .species = species, .gender = UI_NO_VALUE, .level = UI_NO_VALUE, .status = UI_NO_VALUE };
        m.choice[i].caption = lines[i];
        ui_species_types(species, &m.choice[i].type, &t2);
        m.choice[i].front = ui_mon_front_anim((u16)species, 0, in->frame - cur_at, &m.choice[i].front_ox, &m.choice[i].front_oy);
        memset(&m.choice[i].spot, 0, sizeof m.choice[i].spot);
        if (sub >= 2 && sub <= 7) {
            m.choice[i].spot.r.x = (int)(ox + (float)g_ball_x[i] * s) - r;
            m.choice[i].spot.r.y = (int)((float)g_ball_y[i] * s) - r;
            m.choice[i].spot.r.w = m.choice[i].spot.r.h = 2 * r;
        }
    }
    msg[0] = '\0';
    if (sub >= 2) {
        strbuf_text(rdp(w, PW_STRBUF), msg, (int)sizeof msg);
    }
    m.say.words = msg;
    m.say.ask.n = m.say.ask.total = menu ? 2 : 0;
    m.say.ask.longest = "";
    if (menu) {
        ask = tm != NULL && APP_TASKMENU_GetCursorPos != NULL ? APP_TASKMENU_GetCursorPos(tm) != 0 : 0;
        for (i = 0; i < 2; i++) {
            m.say.ask.label[i] = game_text(w, MSG_YES + (u32)i, i == 0 ? "YES" : "NO");
            if (was_ask >= 0 && (ui_spot_hit(&m.say.ask.spot[i]) & EIDOS_UI_HOVER)) {
                ask = i;
            }
        }
        m.say.ask.longest = m.say.ask.label[ui_text_w(m.say.ask.label[1], UI_FONT_LARGE) > ui_text_w(m.say.ask.label[0], UI_FONT_LARGE)];
    }
    if (ask != was_ask) {
        was_ask = ask;
        ask_at = in->frame;
    }
    m.say.ask.cur = ask;
    m.say.ask.cur_age = in->frame - ask_at;
    m.say.ask.press_age = UI_NEVER;
    m.hints.n = 0;
    m.hints.right = "";
    if (sub >= 3 && (sub <= 7 || menu)) {
        ui_page_hint(&m.hints, "A", ui_tr("Choose"));
        if (menu) {
            ui_page_hint(&m.hints, "B", ui_tr("Back"));
        }
        ui_page_hint(&m.hints, menu ? "Up Down" : "Left Right", ui_tr("Move"));
    }
    ui_theme_pages()->first(c, &m);
    view->side = m.room / 2;

    hint = ui_page_hints_input(&m.hints);
    if (menu) {
        for (i = 0; i < 2 && hint < 0; i++) {
            if (ui_spot_hit(&m.say.ask.spot[i]) & EIDOS_UI_CLICK) {
                eidos_ui_tap(220, i == 0 ? 100 : 124, 3);
            }
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    for (i = 0; i < 3 && hint < 0 && sub >= 3 && sub <= 6; i++) {
        if (ui_spot_hit(&m.choice[i].spot) & EIDOS_UI_CLICK) {
            if (i != sel) {
                eidos_ui_tap(g_ball_x[i], g_ball_y[i], 3);
            } else if (sub == 6) {
                eidos_ui_tap(128, 180, 3);      /* the DS's button under the case: here a second click on the ball */
            } else {
                eidos_ui_press(BW_KEY_A, 2);
            }
        }
    }
}

static void starter_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    int outer = -1;
    void *w = psel_work(&outer);
    int cw = c->canvas->w, ch = c->canvas->h;
    int sub, sel, i, mw, mx, closeup, menu, stage = 0;
    float s, ox;
    char msg[256];
    const char *pairs[4];

    view->mode = EIDOS_VIEW_WORLD;
    /* the screen with the 3D (the case, the close-up; before the case
     * opens, the closed gift box): the main engine's, which POWCNT1 bit 15
     * puts on the top screen when set */
    view->world_screen = (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1;
    view->zoom = 1.0f;
    if (w == NULL) {
        return;
    }
    sub = (int)rd32(w, PW_SUBSTATE);
    sel = (int)rd32(w, PW_SELECTED);
    if (debug_on() && (in->frame % 30u) == 0) {
        fprintf(stderr, "starter: state %d sub %d selected %d\n", outer, sub, sel);
    }
    /* before the case opens the game waits for A or a touch under its own
     * prompt: a click is A */
    if (outer == PSEL_ST_PROMPT && sub == 4) {
        EidosUiRect all;

        pairs[0] = "A"; pairs[1] = "OK";
        ui_hints(c, ch - ui_bar_h(c), cw, pairs, 1, NULL);
        all.x = 0; all.y = 0; all.w = cw; all.h = ch;
        if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        return;
    }
    /* after YES (14 to 16, then the fade out, state 10) the game closes its
     * YES / NO a frame later than it changes state: its 2D stays hidden to
     * the end, so the old menu never shows */
    if ((outer == PSEL_ST_CHOICE && sub >= 14) || outer == PSEL_ST_LEAVES) {
        view->hide_2d = 1;
        g_last_sub = -1;
        return;
    }
    if (outer == PSEL_ST_CHOICE && UI_THEME_PAGE(first)) {
        if (sub == 8 && g_last_sub != 8 && sel >= 0 && sel <= 2) {
            eidos_ui_cry((u32)species_of(sel));
        }
        g_last_sub = sub;
        view->hide_2d = 1;
        first_page(c, view, in, w, sub, sel);
        return;
    }
    /* the case (2 to 7, 12, 13) and the close-up (8 to 11); before, the
     * game's own pictures */
    if (outer != PSEL_ST_CHOICE || sub < 2 || sub > 13) {
        g_last_sub = -1;
        return;
    }
    /* the close-up opens: the picked Pokemon's cry, as when it was lit */
    if (sub == 8 && g_last_sub != 8 && sel >= 0 && sel <= 2) {
        eidos_ui_cry((u32)species_of(sel));
    }
    g_last_sub = sub;
    view->hide_2d = 1;
    closeup = sub >= 8 && sub <= 11;
    menu = sub == 11;

    /* the DS screen's place in the window: its height, centred */
    s = (float)ch / 192.0f;
    ox = ((float)cw - 256.0f * s) / 2.0f;

    /* the balls as click targets (the game's own glow marks the one picked) */
    if (!closeup) {
        for (i = 0; i < 3; i++) {
            EidosUiRect r;
            int bx = (int)(ox + (float)g_ball_x[i] * s), by = (int)((float)g_ball_y[i] * s);
            int br = (int)((float)BALL_R * s);
            int st;

            r.x = bx - br; r.y = by - br; r.w = 2 * br; r.h = 2 * br;
            st = eidos_ui_hit(r);
            if (st & EIDOS_UI_CLICK) {
                eidos_ui_tap(g_ball_x[i], g_ball_y[i], 3);
            }
        }
    }

    /* the close-up: the picked Pokemon's box at the bottom left, and when
     * the game asks, YES and NO at the bottom right; the message between
     * them keeps both rooms clear, so it sits the same with or without them */
    if (closeup && sel >= 0 && sel <= 2) {
        stage = themed_stage(c, w, in->frame, sel);
        if (!stage) {
            picture_box(c, in->frame, species_of(sel), 10, ch - ui_bar_h(c) - 6);
        }
    }
    strbuf_text(rdp(w, PW_STRBUF), msg, (int)sizeof msg);
    if (stage) {
        /* the theme's own arrangement: the question, then its two answers */
        const UiThemeOps *t = ui_theme_active();

        if (msg[0] != '\0' && !t->starter_ask(c, msg, 0)) {
            message_box(c, 10, ch - ui_bar_h(c) - 6, cw - 20, msg);
        }
        if (menu) {
            void *tm = rdp(w, PW_TASKMENU);
            int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL) ? APP_TASKMENU_GetCursorPos(tm) : 0;
            int hover = -1;
            EidosUiRect r[2];

            for (i = 0; i < 2; i++) {
                t->starter_answer_rect(c, i, &r[i]);
                if (eidos_ui_hit(r[i]) & EIDOS_UI_HOVER) {
                    hover = i;
                }
            }
            if (r[0].y == r[1].y) {
                /* side by side: left and right move the game's cursor too */
                u32 k = eidos_ui_keys_pressed();

                eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
                if ((k & BW_KEY_LEFT) && cur == 1) {
                    eidos_ui_press(BW_KEY_UP, 2);
                } else if ((k & BW_KEY_RIGHT) && cur == 0) {
                    eidos_ui_press(BW_KEY_DOWN, 2);
                }
            }
            for (i = 0; i < 2; i++) {
                t->starter_answer(c, &r[i], game_text(w, MSG_YES + (u32)i, i == 0 ? "YES" : "NO"),
                                  hover >= 0 ? hover == i : cur == i);
                if (eidos_ui_hit(r[i]) & EIDOS_UI_CLICK) {
                    eidos_ui_tap(220, i == 0 ? 100 : 124, 3);
                }
            }
        }
        msg[0] = '\0';
        menu = 0;
        pairs[0] = "A"; pairs[1] = "Choose";
        pairs[2] = "B"; pairs[3] = "Back";
        {
            static const u32 keys[2] = { BW_KEY_A, BW_KEY_B };

            ui_hints(c, ch - ui_bar_h(c), cw, pairs, sub == 11 ? 2 : 1, keys);
        }
        if (sub == 11 && eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    mx = 10 + BOX_W + BOX_GAP;
    mw = cw - 2 * mx;
    if (!closeup && msg[0] != '\0' && ui_wrap(msg, mw - 20, UI_FONT_LARGE, NULL, NULL) > 1) {
        /* no close-up, so no rooms to keep clear: a line that would wrap
         * in the narrow middle (a tablet's canvas) takes the full width */
        int full = cw - 20;

        if (ui_wrap(msg, full - 20, UI_FONT_LARGE, NULL, NULL) < ui_wrap(msg, mw - 20, UI_FONT_LARGE, NULL, NULL)) {
            int tw = ui_text_w(msg, UI_FONT_LARGE) + 20;

            mw = tw < full ? tw : full;
            mx = (cw - mw) / 2;
        }
    }
    if (msg[0] != '\0') {
        /* over the case a theme may write the line its own way */
        const UiThemeOps *t = ui_theme_active();

        if (closeup || t->starter_ask == NULL || !t->starter_ask(c, msg, 1)) {
            message_box(c, mx, ch - ui_bar_h(c) - 6, mw, msg);
        }
    }
    if (menu) {
        void *tm = rdp(w, PW_TASKMENU);
        int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL) ? APP_TASKMENU_GetCursorPos(tm) : 0;
        int bx = cw - 10 - BOX_W, hover = -1;
        EidosUiRect r[2];

        for (i = 0; i < 2; i++) {
            r[i].x = bx;
            r[i].y = ch - ui_bar_h(c) - 6 - 2 * 26 - 4 + i * 30;
            r[i].w = BOX_W;
            r[i].h = 26;
            if (eidos_ui_hit(r[i]) & EIDOS_UI_HOVER) {
                hover = i;
            }
        }
        if (ui_theme_active()->choice_row != NULL) {
            /* a theme: its own choice box, over the message's right end */
            int lw = 84, lh = 2 * 18 + 8, lx = cw - 10 - lw, ly = ch - ui_bar_h(c) - 6 - 40 - 6 - lh;

            ui_textbox_frame(c, UI_TEXTBOX_NARRATION, lx, ly, lw, lh);
            hover = -1;
            for (i = 0; i < 2; i++) {
                r[i].x = lx + 3;
                r[i].y = ly + 4 + i * 18;
                r[i].w = lw - 6;
                r[i].h = 18;
                if (eidos_ui_hit(r[i]) & EIDOS_UI_HOVER) {
                    hover = i;
                }
            }
            for (i = 0; i < 2; i++) {
                ui_theme_active()->choice_row(c, UI_CHOICE_WHITE, r[i].x, r[i].y, r[i].w, r[i].h,
                                              game_text(w, MSG_YES + (u32)i, i == 0 ? "YES" : "NO"),
                                              hover >= 0 ? hover == i : cur == i);
                if (eidos_ui_hit(r[i]) & EIDOS_UI_CLICK) {
                    eidos_ui_tap(220, i == 0 ? 100 : 124, 3);
                }
            }
        } else
        for (i = 0; i < 2; i++) {
            ui_menu_row(c, r[i].x, r[i].y, r[i].w, game_text(w, MSG_YES + (u32)i, i == 0 ? "YES" : "NO"),
                        NULL, hover < 0 && cur == i, hover == i);
            if (eidos_ui_hit(r[i]) & EIDOS_UI_CLICK) {
                eidos_ui_tap(220, i == 0 ? 100 : 124, 3);
            }
        }
    }

    /* the keys */
    pairs[0] = "A"; pairs[1] = "Choose";
    pairs[2] = "B"; pairs[3] = "Back";
    {
        /* a touch on a hint is its key */
        static const u32 keys[2] = { BW_KEY_A, BW_KEY_B };

        ui_hints(c, ch - ui_bar_h(c), cw, pairs, menu ? 2 : 1, keys);
    }
    if (menu && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void starter_reset(void)
{
    g_last_sub = -1;
    g_text_ok[0] = g_text_ok[1] = 0;
    g_pic_species = -1;
}

static const EidosUiRecipe recipe_starter = { "starter", starter_match, starter_run, starter_reset, 0 };

const EidosUiRecipe *const ui_recipes_starter[] = { &recipe_starter };
const u32 ui_recipes_starter_count = 1;
