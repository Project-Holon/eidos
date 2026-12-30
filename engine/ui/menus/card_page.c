/*
 * engine/ui/menus/card_page.c -- the Trainer Card as a page the theme
 * draws (pages/card.h): the model from the card's profile, with the game's
 * own pictures of the card and of the Leaders, and the pointer on it.
 */

#include "g3d.h"
#include "menus.h"
#include "../theme_pages.h"
#include "card_page.h"

/* TrainerCardProfile (src/game/ov010/field_event_types.h) */
#define TC_VERSION 0x00u        /* the game the card is of: 0x14 White, 0x15 Black */
#define TC_STAGE   0x03u
#define TC_BITS    0x04u        /* bit 1 the sex, bit 2 the Pokedex's row shows */
#define TC_BADGES  0x08u
#define TC_NAME    0x0Au
#define TC_DEX     0x24u
#define TC_ID      0x28u
#define TC_NATURE  0x48u
#define TC_WORDS   0x6Cu        /* the easy chat sentence                    */
#define VERSION_WHITE 0x14u
/* ViewerWork (src/game/ov111/viewer_types.h) */
#define VIEWER_HEAP 0x00u

#define TC_SIGNED  0x74u        /* the signature: 192 x 64, a bit a dot, 24 x 8 tiles of 8 x 8 */

/* The card's texts (a/0/0/2): from NATURE_TEXTS the natures, from
 * LEADER_TEXTS and BADGE_TEXTS three lines a Gym, the first "Striaton City Gym
 * Leader|Cilan" and "Trio Badge|Received: ...".  The Gym itself is named by
 * the Town Map's texts. */
#define BANK_CARD    0xBB
#define BANK_MAP     185
#define NATURE_TEXTS 0x1Fu
#define LEADER_TEXTS 0x3Du
#define BADGE_TEXTS  0x58u
#define LEADER_WHITE 1u         /* White's eighth Leader comes after Black's */
static const u8 k_gym_text[UI_CARD_BADGES] = { 0x07, 0x0C, 0x11, 0x18, 0x1F, 0x24, 0x29, 0x2E };

/* ---- the game's pictures ---- */

/* The archive of the card (UI_ARC_CARD): each game's characters, the screens
 * of its front and its back (ov111 VIEWER_MAIN_GetBgParamA, _GetBgParamB,
 * d_021C85D8), the first of its palettes, one a stage (d_021C8E20), and the
 * textures of its eight Leaders' faces. */
static const struct { u32 chars, screen[2], palette, faces; } k_art[2] = {
    { 0x1C, { 0x29, 0x24 }, 5, 50 },    /* Black */
    { 0x20, { 0x2A, 0x27 }, 15, 49 },   /* White */
};

static UiImage g_face_picture[2], g_leader[UI_CARD_BADGES], g_badge[UI_CARD_BADGES];
static int g_art_white = -1, g_art_stage = -1;
static u32 g_art_gen;

static UiImage picture_new(int w, int h)
{
    UiImage im = { 0, 0, NULL };

    im.rgba = (u8 *)calloc((size_t)w * (size_t)h, 4);
    if (im.rgba != NULL) {
        im.w = w;
        im.h = h;
    }
    return im;
}

static void picture_free(UiImage *im)
{
    free((void *)im->rgba);
    im->rgba = NULL;
    im->w = im->h = 0;
}

/* The part of `from` at (x, y), w x h, as a picture of its own. */
static UiImage picture_cut(const u8 *from, int from_w, int x, int y, int w, int h)
{
    UiImage im = picture_new(w, h);
    int row;

    for (row = 0; im.rgba != NULL && row < h; row++) {
        memcpy((u8 *)im.rgba + (size_t)row * (size_t)w * 4, from + ((size_t)(y + row) * (size_t)from_w + (size_t)x) * 4,
               (size_t)w * 4);
    }
    return im;
}

/* The Leaders' faces: a texture each, the face in the middle 48 x 48 of 64 x 64. */
void card_leaders(u32 member, UiImage faces[8])
{
    u32 size = 0, bs = 0, i;
    u8 *data = ui_arc_member(UI_ARC_CARD, member, &size);
    const u8 *blk = data != NULL ? g3d_container_block(data, size, "TEX0", &bs) : NULL;
    G3dTex0 t;

    for (i = 0; blk != NULL && g3d_tex0_parse(&t, blk, bs) == 0 && i < UI_CARD_BADGES; i++) {
        G3dTexture tex;

        memset(&tex, 0, sizeof tex);
        if (g3d_tex0_decode(&t, i, &tex) == 0 && tex.rgba != NULL && tex.width >= 56 && tex.height >= 56) {
            faces[i] = picture_cut(tex.rgba, (int)tex.width, 8, 8, 48, 48);
        }
        g3d_texture_free(&tex);
    }
    free(data);
}

/* A badge without the empty rows and columns round it. */
static UiImage badge_cut(const UiImage *im)
{
    int x, y, x0 = im->w, y0 = im->h, x1 = -1, y1 = -1;
    const UiImage none = { 0, 0, NULL };

    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4 + 3] != 0) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
        }
    }
    return x1 < x0 ? none : picture_cut(im->rgba, im->w, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

static void art_load(int white, int stage)
{
    int i;

    if (g_art_gen != eidos_ui_data_generation() || g_art_white != white) {
        for (i = 0; i < UI_CARD_BADGES; i++) {
            const UiImage *b = card_badge(i);

            picture_free(&g_leader[i]);
            picture_free(&g_badge[i]);
            if (b != NULL) {
                g_badge[i] = badge_cut(b);
            }
        }
        card_leaders(k_art[white].faces, g_leader);
        g_art_stage = -1;
    }
    if (g_art_stage != stage) {
        for (i = 0; i < 2; i++) {
            picture_free(&g_face_picture[i]);
            g_face_picture[i] = ui_arc_screen(UI_ARC_CARD, k_art[white].chars, k_art[white].screen[i],
                                              k_art[white].palette + (u32)stage, UI_CARD_PICTURE_W, UI_CARD_PICTURE_H);
        }
    }
    g_art_white = white;
    g_art_stage = stage;
    g_art_gen = eidos_ui_data_generation();
}

/* ---- what the player says ---- */

extern void *PMSI_PARAM_ToString(const void *sentence, unsigned int heapId) MN_WEAK;
extern void  STRBUF_Delete(void *strbuf) MN_WEAK;
extern u16  *STRBUF_GetChars(void *strbuf) MN_WEAK;
extern u16   STRBUF_GetLength(void *strbuf) MN_WEAK;

/* Put into words by the game, on its own thread (it uses the game's heap), once a card. */
static struct {
    u8 sentence[8];
    u32 heap;
    char text[120];
    int made;
    volatile int busy;
} g_words;

static void words_make(void *arg)
{
    (void)arg;
    g_words.text[0] = '\0';
    if (PMSI_PARAM_ToString != NULL && STRBUF_GetChars != NULL && STRBUF_GetLength != NULL) {
        void *sb = PMSI_PARAM_ToString(g_words.sentence, g_words.heap);

        if (sb != NULL) {
            (void)ui_strbuf_utf8(sb, g_words.text, (int)sizeof g_words.text, 0);
            if (STRBUF_Delete != NULL) {
                STRBUF_Delete(sb);
            }
        }
    }
    g_words.made = 1;
    g_words.busy = 0;
}

static const char *words_of(const CardInfo *ci)
{
    if (g_words.busy) {
        return "";
    }
    if (g_words.made && memcmp(g_words.sentence, (const u8 *)ci->prof + TC_WORDS, 8) == 0) {
        return g_words.text;
    }
    if (ci->kind == CK_CARD) {
        memcpy(g_words.sentence, (const u8 *)ci->prof + TC_WORDS, 8);
        g_words.heap = rd16(ci->vw, VIEWER_HEAP);
        g_words.made = 0;
        g_words.busy = 1;
        if (!eidos_ui_game_call(words_make, NULL)) {
            g_words.busy = 0;
        }
    }
    return "";
}

/* ---- the Badges' words, the signature ---- */

static int g_picks, g_step;     /* the page goes through the Badges; the step the keys asked for */

int card_page_picks(int step)
{
    if (step != 0 && g_picks) {
        g_step = step;
    }
    return g_picks;
}

/* A line of a text of the game with several (0 the first), without what is behind it. */
static void line_of(const char *text, int line, char *out, int cap)
{
    const char *end;

    for (; line > 0 && (text = strchr(text, '\n')) != NULL; line--) {
        text++;
    }
    if (text == NULL) {
        text = "";
    }
    end = strchr(text, '\n');
    snprintf(out, (size_t)cap, "%.*s", end != NULL ? (int)(end - text) : (int)strlen(text), text);
}

static void read_badge_words(UiCardPage *m, int white)
{
    static struct { char name[48], place[64], leader[48]; } w[UI_CARD_BADGES];
    static char won[32];
    int i;

    for (i = 0; i < UI_CARD_BADGES; i++) {
        const u32 row = (u32)i + (i == UI_CARD_BADGES - 1 && white ? LEADER_WHITE : 0u);

        w[i].name[0] = w[i].place[0] = w[i].leader[0] = '\0';
        if (m->badge[i].won) {
            line_of(ui_game_text(2, BANK_CARD, BADGE_TEXTS + 3u * (u32)i), 0, w[i].name, (int)sizeof w[i].name);
            line_of(ui_game_text(2, BANK_CARD, LEADER_TEXTS + 3u * row), 1, w[i].leader, (int)sizeof w[i].leader);
            line_of(ui_game_text(2, BANK_MAP, k_gym_text[i]), 0, w[i].place, (int)sizeof w[i].place);
        }
        m->badge[i].name = w[i].name;
        m->badge[i].place = w[i].place;
        m->badge[i].leader_name = w[i].leader;
    }
    snprintf(won, sizeof won, ui_tr(m->n_won == 1 ? "%d Badge" : "%d Badges"), m->n_won);
    m->n_won_words = won;
}

/* ---- what the page of the Badges asks (badges_page.c) ---- */

struct BadgeDate { u8 year, month, day, none; };        /* arm9/trcard_sign_shared_types.h */
extern struct BadgeDate TRCARD_SIGN_GetBadgeDate(void *sign, int badge) __attribute__((weak));
extern void *GAME_DATA_GetTrainerCardSign(void *gameData) __attribute__((weak));

int card_badge_won(const CardInfo *ci, int badge)
{
    return (int)(rd16(ci->prof, TC_BADGES) >> badge & 1u);
}

void card_player_words(const CardInfo *ci, char *name, int cap)
{
    (void)ui_utf8((const u16 *)((const u8 *)ci->prof + TC_NAME), 8, name, cap, 0);
}

/* The day of a Badge stands in the player's own save alone: "" on another player's card. */
static void badge_day(const CardInfo *ci, int badge, char *out, int cap)
{
    void *gd = game_data(), *sign = gd != NULL && GAME_DATA_GetTrainerCardSign != NULL ? GAME_DATA_GetTrainerCardSign(gd) : NULL;
    struct BadgeDate d;
    char number[3][8], t[160];
    const char *slot[3] = { number[0], number[1], number[2] };
    const UiTextTags tags = { slot, 3, NULL, NULL, NULL, NULL };

    out[0] = '\0';
    if (sign == NULL || TRCARD_SIGN_GetBadgeDate == NULL || (rd8(ci->prof, TC_BITS) & 0x20u) != 0u) {
        return;
    }
    d = TRCARD_SIGN_GetBadgeDate(sign, badge);
    if (d.month == 0u) {
        return;
    }
    snprintf(number[0], sizeof number[0], "%u", 2000u + d.year);
    snprintf(number[1], sizeof number[1], "%u", d.month);
    snprintf(number[2], sizeof number[2], "%u", d.day);
    (void)ui_bank_text(2, BANK_CARD, BADGE_TEXTS + 3u * (u32)badge, t, (int)sizeof t, UI_TEXT_LINES, &tags);
    line_of(t, 1, out, cap);
}

void card_badge_words(const CardInfo *ci, int badge, CardBadgeWords *w)
{
    const u32 row = (u32)badge + (badge == UI_CARD_BADGES - 1 && rd8(ci->prof, TC_VERSION) == VERSION_WHITE ? LEADER_WHITE : 0u);

    line_of(ui_game_text(2, BANK_CARD, LEADER_TEXTS + 3u * row), 0, w->place, (int)sizeof w->place);
    line_of(ui_game_text(2, BANK_CARD, LEADER_TEXTS + 3u * row), 1, w->leader, (int)sizeof w->leader);
    snprintf(w->says, sizeof w->says, "%s", ui_game_text(2, BANK_CARD, LEADER_TEXTS + 3u * row + 2u));
    line_of(ui_game_text(2, BANK_CARD, BADGE_TEXTS + 3u * (u32)badge), 0, w->name, (int)sizeof w->name);
    snprintf(w->does, sizeof w->does, "%s", ui_game_line(2, BANK_CARD, BADGE_TEXTS + 3u * (u32)badge + 1u));
    badge_day(ci, badge, w->date, (int)sizeof w->date);
}

/* Black and White have their Leaders as models here, and no page of a theme shows them yet. */
const UiImage *card_leader_figure(int badge)
{
    (void)badge;
    return NULL;
}

const UiImage *card_player_figure(const CardInfo *ci)
{
    (void)ci;
    return NULL;
}

/* The next Badge the player has, from `at` on in steps of `step`; `at` itself when there is none. */
static int next_badge(const UiCardPage *m, int at, int step)
{
    int i;

    for (i = at + step; i >= 0 && i < UI_CARD_BADGES; i += step) {
        if (m->badge[i].won) {
            return i;
        }
    }
    return at;
}

/* The Badge picked: the first one, then as the keys and the pointer say. */
static void pick_badge(UiCardPage *m, const EidosUiFrame *in)
{
    static u32 since;
    int i, now = m->badge_cur;

    if (m->n_won == 0) {
        m->badge_cur = UI_NO_VALUE;
        g_step = 0;
        return;
    }
    if (m->in.age == 0 || now < 0 || now >= UI_CARD_BADGES || !m->badge[now].won) {
        now = next_badge(m, -1, 1);
        since = in->frame;
    }
    if (g_step != 0) {
        now = next_badge(m, now, g_step);
        g_step = 0;
    }
    for (i = 0; m->picks_badge && m->face == UI_CARD_FRONT && i < UI_CARD_BADGES; i++) {
        if (m->badge[i].won && (ui_spot_hit(&m->badge[i].spot) & EIDOS_UI_CLICK) != 0) {
            now = i;
        }
    }
    if (now != m->badge_cur && m->in.age != 0) {
        since = in->frame;
    }
    m->badge_cur = now;
    m->badge_age = in->frame - since;
}

static const UiImage *signature_of(const CardInfo *ci)
{
    static u8 px[192 * 64 * 4];
    static const UiImage im = { 192, 64, px };
    const u8 *bits = (const u8 *)ci->prof + TC_SIGNED;
    int x, y, any = 0;

    for (y = 0; y < 64; y++) {
        for (x = 0; x < 192; x++) {
            const int on = bits[((y / 8) * 24 + x / 8) * 8 + y % 8] >> (x % 8) & 1;

            px[(y * 192 + x) * 4 + 3] = on ? 255 : 0;
            any |= on;
        }
    }
    return any ? &im : NULL;
}

/* ---- the page ---- */

static void add_fact(UiCardPage *m, int kind, u32 label, const char *word, const char *value)
{
    UiCardFact *f = &m->fact[m->n_fact++];

    f->kind = kind;
    f->label = card_label(label, word);
    f->value = value;
}

const char *card_nature(u32 nature)
{
    return ui_game_text(2, BANK_CARD, NATURE_TEXTS + nature % 25u);
}

static void read_front(UiCardPage *m, const CardInfo *ci)
{
    static char name[40], nature[48], id[8], dex[8], played[16], money[24];
    const u32 bits = rd8(ci->prof, TC_BITS), badges = rd16(ci->prof, TC_BADGES);
    const int sex = (int)(bits >> 1 & 1u);
    int i;

    m->n_fact = 0;
    (void)ui_utf8((const u16 *)((const u8 *)ci->prof + TC_NAME), 8, name, (int)sizeof name, 0);
    add_fact(m, UI_CARD_NAME, 0, "NAME", name);
    snprintf(nature, sizeof nature, "%s", card_nature(rd32(ci->prof, TC_NATURE)));
    add_fact(m, UI_CARD_NATURE, 2, "NATURE", nature);
    snprintf(id, sizeof id, "%05u", rd16(ci->prof, TC_ID));
    add_fact(m, UI_CARD_ID, 5, "ID No.", id);
    if ((bits & 4u) != 0u) {
        snprintf(dex, sizeof dex, "%u", rd32(ci->prof, TC_DEX));
        add_fact(m, UI_CARD_DEX, 3, "POK\xC3\x89" "DEX", dex);
    }
    card_time(ci, played, (int)sizeof played);
    add_fact(m, UI_CARD_TIME, 6, "TIME", played);
    card_money(ci, money, (int)sizeof money);
    add_fact(m, UI_CARD_MONEY, 4, "MONEY", money);

    if (PIC_STALE(sex)) {
        menu_pic_load(sex);
    }
    m->player = g_menu_pic_ok == 1 ? &g_menu_pic_im : NULL;
    m->stage = ui_clamp((int)rd8(ci->prof, TC_STAGE), 0, 5);
    art_load(rd8(ci->prof, TC_VERSION) == VERSION_WHITE, m->stage);
    m->n_won = 0;
    for (i = 0; i < 2; i++) {
        m->picture[i] = g_face_picture[i].rgba != NULL ? &g_face_picture[i] : NULL;
    }
    for (i = 0; i < UI_CARD_BADGES; i++) {
        m->badge[i].won = (int)(badges >> i & 1u);
        m->n_won += m->badge[i].won;
        m->badge[i].badge = g_badge[i].rgba != NULL ? &g_badge[i] : NULL;
        m->badge[i].leader = g_leader[i].rgba != NULL ? &g_leader[i] : NULL;
    }
}

static u32 g_ending;            /* keys held as the signing or the change ended: they are not the card's */

int card_page_busy(void)
{
    return card_signing() || card_changing() || card_badges_on() || g_ending != 0u;
}

int card_page(EidosUiCtx *c, const EidosUiFrame *in, const CardInfo *ci, int back_face, u32 turn_age, int *scroll)
{
    static UiCardPage m;
    static BackRow rows[CARD_ROW_MAX];
    static u32 seen, opened;
    static char clock[8], class_name[48];
    int i, hint, still, was, badges;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        g_ending = 0;
        card_badges_close();
        opened = in->frame;
        g_words.made = 0;               /* (the player may have changed the sentence) */
    }
    seen = in->frame;
    if (card_badges_on()) {
        card_badges_page(c, in, ci);
        g_ending = card_badges_on() ? 0u : ~0u;
        return CARD_DO_NOTHING;
    }
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    snprintf(class_name, sizeof class_name, "%s", card_class(ci));
    ui_page_top(&m.top, ui_tr("TRAINER CARD"), class_name, clock, (int)sizeof clock);
    m.face = back_face ? UI_CARD_BACK : UI_CARD_FRONT;
    m.turn_age = turn_age;
    m.records_title = ui_tr("RECORDS");
    m.badges_title = ui_tr("GYM BADGES");
    m.words = words_of(ci);
    read_front(&m, ci);
    read_badge_words(&m, rd8(ci->prof, TC_VERSION) == VERSION_WHITE);
    pick_badge(&m, in);
    m.signature = signature_of(ci);
    m.unsigned_words = ui_tr("No signature yet");

    m.records.total = card_back_rows(ci, rows);
    for (i = 0; i < m.records.total; i++) {
        m.records.row[i].label = rows[i].label;
        m.records.row[i].value = rows[i].value;
    }
    if (m.records.seen > 0) {
        *scroll -= eidos_ui_wheel(ui_spot_box(&m.records.list));
        *scroll = ui_clamp(*scroll, 0, m.records.total > m.records.seen ? m.records.total - m.records.seen : 0);
    }
    m.records.first = *scroll;

    m.hints.n = 0;
    m.hints.right = "";
    m.hints.hint[m.hints.n].key = "A";
    m.hints.hint[m.hints.n++].what = ui_tr("Flip");
    if (m.picks_badge && m.face == UI_CARD_FRONT && m.n_won > 1) {
        m.hints.hint[m.hints.n].key = "Up Down";
        m.hints.hint[m.hints.n++].what = ui_tr("Badge");
    }
    still = ci->stable && turn_age == UI_NEVER;
    if (m.face == UI_CARD_BACK ? m.sign.can && m.sign.paper.r.w > 0 : m.change.can && m.change.spot[UI_CHANGE_CLASS].r.w > 0) {
        m.hints.hint[m.hints.n].key = "START";
        m.hints.hint[m.hints.n++].what = ui_tr(m.face == UI_CARD_BACK ? "Sign" : "Change");
    }
    badges = card_badges_can() && m.face == UI_CARD_FRONT ? m.hints.n : -1;
    if (badges >= 0) {
        ui_page_hint(&m.hints, "SELECT", ui_tr("Badges"));
    }
    m.hints.hint[m.hints.n].key = "B";
    m.hints.hint[m.hints.n++].what = ui_tr("Back");
    card_sign_fill(&m, ci, in, still && back_face);
    card_change_fill(&m, ci, in, still && !back_face);

    ui_theme_pages()->card(c, &m);
    g_picks = m.picks_badge;

    was = card_signing() || card_changing();
    i = card_sign_input(&m, ci) || card_change_input(&m, ci, in);
    g_ending = (was && !card_page_busy() ? ~0u : g_ending) & bw_input_player_buttons();
    eidos_ui_take_keys(g_ending);
    if (i || was || card_page_busy()) {
        return CARD_DO_NOTHING;
    }

    hint = ui_page_hints_tapped(&m.hints);
    if (badges >= 0 && still) {
        eidos_ui_take_keys(BW_KEY_SELECT);
        /* A picks no Badge, it turns the card: the page of the Badges has a key of its own, a second click on one opens it */
        for (i = 0; m.picks_badge && i < UI_CARD_BADGES; i++) {
            if (i == m.badge_cur && m.badge_age > 0 && (ui_spot_hit(&m.badge[i].spot) & EIDOS_UI_CLICK) != 0) {
                break;
            }
        }
        if (hint == badges || (eidos_ui_keys_pressed() & BW_KEY_SELECT) != 0u || (m.picks_badge && i < UI_CARD_BADGES)) {
            card_badges_open(m.badge_cur, in);
            return CARD_DO_NOTHING;
        }
    }
    if ((hint >= 0 && hint == m.hints.n - 1) || eidos_ui_right_click()) {
        return CARD_DO_LEAVE;
    }
    if (hint > 0 && strcmp(m.hints.hint[hint].key, "START") == 0) {
        eidos_ui_hint_press(BW_KEY_START);
        return CARD_DO_NOTHING;
    }
    if (hint == 0 || (hint == -1 && (ui_spot_hit(&m.card) & EIDOS_UI_CLICK) != 0)) {
        return CARD_DO_TURN;
    }
    return CARD_DO_NOTHING;
}
