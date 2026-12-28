/*
 * engine/ui/menus/taglog.c -- the Tag Log.
 */

#include "menus.h"
#include "../theme_pages.h"

extern u32    ZONEDATA_GetPlaceNameId(u32 zone) MN_WEAK;

/* ------------------------------------------------------------------ */
/* The Tag Log                                                         */
/* ------------------------------------------------------------------ */

/*
 * taglog: the C-Gear's Tag Log, the field's lower screen in mode 4 (overlay
 * 32, the game's BEACON_VIEW, src/game/ov032/beacon_view.c), with the
 * second pair of screens a touched row opens there (overlay 216: a profile
 * and the map) on the same page: the passers-by at the left, newest first,
 * the chosen one's profile beside them.  The field's own recipe draws it
 * (engine/ui/field/ lower_run): the field goes on under it as it does under
 * the DS's lower screen, and the keys are the page's.
 *
 * The list is the view's own log (BeaconViewWork.recordLog, a ring of 30
 * records, GAME_BEACON_ACCESSOR_TableRingGet); the game's list shows four
 * of them from scrollTop.  The cursor is the page's own: the game has none.
 * What the game does, its own touch buttons do (BEACON_VIEW_UpdateListTouch,
 * BEACON_VIEW_UpdateSelectTouch), each tapped only in the state that reads
 * it:
 *   - thank (A): the smiley (mode 0), then the chosen row once the game
 *     asks who (mode 5, step 2).  A row is touched in that state alone: in
 *     mode 0 a touched row opens the DS's detail screens.
 *   - a message to the passers-by (Y): the speech bubble; the game opens
 *     its text entry ("What's your message to passersby?") and sends what
 *     is written as news ('Said "..."').  It is not the greeting of a
 *     row's second line, which the record carries from the save.
 *   - back (B): the return button; the smiley again while the game asks who.
 * For a thank the game's four rows are first brought to the chosen row (its
 * two arrows, tapped while its list is at rest), so the row is one the game
 * takes a touch on.  They are not moved otherwise: each step plays the
 * game's scroll sound.
 *
 * The page steps aside while the game asks a Pass Power question (a record
 * of a passer-by who used one, or the Pass Powers button): the game puts
 * its own CHECK / YES / NO buttons on the lower screen (the work's five
 * task-menu slots, 0xC0, 0x10 apart), which the page does not draw yet, so
 * the field's recipe shows the game's lower screen as its sheet meanwhile.
 *
 * BeaconViewWork (beacon_view_types.h): recordLog 0x3C, mode 0x68, step
 * 0x6C, eventFlags 0x70 (a leave is asked), endRequest 0x72 (it runs),
 * recordCount 0x7B, scrollTop 0x7C, visibleRows 0x7D, busyCount 0xA8,
 * stringList 0x120 (the message its strip shows), playTime 0x2D4 (the
 * people met in all).  Its words are a/0/0/2 member 8 (11 on a Japanese
 * cartridge, not read, as the other screens' banks): 0 "N Ppl.", 1
 * "Total: N".  A record is a GameBeaconInfo (arm9/game_beacon_types.h,
 * 0x5C bytes).
 */
#define TL_OVERLAY_ID 32
#define TL_BANK      8
#define TL_INFO_SIZE 0x5C
#define TL_MAX       30

extern int   ov010_GAME_BEACON_ACCESSOR_TableRingGet(const void *table, void *info, u16 *time, int offset) MN_WEAK;
extern void  ov010_GAME_BEACON_ACCESSOR_GetFavoriteColorRgb(u16 *rgb, const void *info) MN_WEAK;
extern void *bw_dsref_ov032_d_021F356C MN_WEAK;     /* the two arrows' touch fans: five points each */
extern void *bw_dsref_ov032_d_021F3538 MN_WEAK;     /* a fan's three triangles: three points each */
extern u16  *STRBUF_GetChars(void *strbuf) MN_WEAK;
extern u16   STRBUF_GetLength(void *strbuf) MN_WEAK;

typedef struct TlRow {
    u8 info[TL_INFO_SIZE];
    u16 time;               /* when it was received: hour << 8 | minute */
} TlRow;

enum { TL_NONE, TL_THANK, TL_GREET, TL_CLOSE };

static struct {
    void *work;             /* the view this state is of */
    int sel, top;           /* the chosen row and the first row shown, from the newest */
    u32 sel_id;             /* the chosen passer-by's trainer number: the cursor stays on them */
    int sel_ok;
    int want;               /* TL_*: what the player asked for, done when the game reads its button */
    u32 want_id;            /* TL_THANK: whom */
    int row_sent;           /* TL_THANK: their row was touched */
    u32 tap_at;             /* the frame of the last tap */
    char news[240];         /* the game's message */
    u32 news_at;            /* the frame it came */
    u32 last_step;
    int shown;              /* the rows the style had room for, as it last drew the page */
    int nbox;               /* the rows it drew and where: the pointer's targets */
    UiSpot spot[UI_TAGLOG_ROWS];
    int strip;              /* the theme sets them side by side */
    int sheet_style;        /* the style's profile is a sheet brought in over the list */
    int sheet, slide;       /* the sheet is asked in; how far it is (0 to 256) */
    u32 seen;               /* the frame the page was last drawn */
} g_tl;

static u32 tl_w(const TlRow *r, u32 off)
{
    u32 v;

    memcpy(&v, r->info + off, 4);
    return v;
}

static u32 tl_id(const TlRow *r)
{
    return (u32)(r->info[0x10] | (r->info[0x11] << 8));
}

static int tl_rank(const TlRow *r)
{
    return (int)((tl_w(r, 0x0C) >> 9) & 7u);
}

static void tl_chars(const TlRow *r, u32 off, int count, char *out, int max)
{
    u16 u[12];

    memcpy(u, r->info + off, (size_t)count * 2);
    u[count] = 0xFFFFu;
    (void)ui_utf8(u, count, out, max, 0);
}

/* The passer-by's colour (the game's row is a panel in it). */
static u32 tl_colour(const TlRow *r)
{
    u16 c = 0x7FFFu;

    if (ov010_GAME_BEACON_ACCESSOR_GetFavoriteColorRgb != NULL) {
        ov010_GAME_BEACON_ACCESSOR_GetFavoriteColorRgb(&c, r->info);
    }
    return (((u32)(c & 31u) * 255u / 31u) << 16) | (((u32)((c >> 5) & 31u) * 255u / 31u) << 8)
           | ((u32)((c >> 10) & 31u) * 255u / 31u);
}

static int tl_read(void *w, TlRow *rows)
{
    void *log = rdp(w, 0x3C);
    int n = (int)rd8(w, 0x7B), i;

    if (log == NULL || ov010_GAME_BEACON_ACCESSOR_TableRingGet == NULL || !bw_overlay_is_loaded(10)) {
        return 0;
    }
    if (n > TL_MAX) {
        n = TL_MAX;
    }
    for (i = 0; i < n; i++) {
        if (!ov010_GAME_BEACON_ACCESSOR_TableRingGet(log, rows[i].info, &rows[i].time, i)) {
            break;
        }
    }
    return i;
}

/* A Strbuf of the game as one line of UTF-8. */
static void tl_strbuf(void *sb, char *out, int max)
{
    char *p;

    out[0] = '\0';
    if (sb == NULL || STRBUF_GetChars == NULL || STRBUF_GetLength == NULL) {
        return;
    }
    (void)ui_strbuf_utf8(sb, out, max, 0);
    for (p = out; *p != '\0'; p++) {
        if (*p == '\n') {
            *p = ' ';
        }
    }
}

/* A point inside the touch fan of the game's arrow j (0: to the newer rows,
 * 1: to the older ones), BEACON_VIEW_HitTestIcon's first triangle. */
static int tl_arrow(int j, int *x, int *y)
{
    const s32 *v;
    const u8 *t;

    if (&bw_dsref_ov032_d_021F356C == NULL || bw_dsref_ov032_d_021F356C == NULL
        || &bw_dsref_ov032_d_021F3538 == NULL || bw_dsref_ov032_d_021F3538 == NULL) {
        return 0;
    }
    v = (const s32 *)bw_dsref_ov032_d_021F356C + j * 10;
    t = (const u8 *)bw_dsref_ov032_d_021F3538;
    if (t[0] > 4 || t[1] > 4 || t[2] > 4) {
        return 0;
    }
    *x = (v[t[0] * 2] + v[t[1] * 2] + v[t[2] * 2]) / 3;
    *y = (v[t[0] * 2 + 1] + v[t[1] * 2 + 1] + v[t[2] * 2 + 1]) / 3;
    return 1;
}

static void tl_tap(int x, int y)
{
    tap(x, y);
    g_tl.tap_at = g_menu_frame;
    if (debug_on()) {
        fprintf(stderr, "ui: taglog tap %d,%d at %u (want %d)\n", x, y, g_menu_frame, g_tl.want);
    }
}

/* Bring row n into the game's four: a tap on the arrow that leads there.
 * Returns 1 while it is outside them. */
static int tl_scroll_to(void *w, int n)
{
    int gtop = (int)rd8(w, 0x7C), vis = (int)rd8(w, 0x7D), x, y;

    if (n >= gtop && n < gtop + vis) {
        return 0;
    }
    if (tl_arrow(n < gtop ? 0 : 1, &x, &y)) {
        tl_tap(x, y);
    }
    return 1;
}

/* The game's buttons (BEACON_VIEW_HitTestActorTouch: 24 x 24 at x 132, 164,
 * 196 and 228, y 172): the greeting, thank, return. */
#define TL_BTN_Y      184
#define TL_BTN_GREET  176
#define TL_BTN_THANK  208
#define TL_BTN_RETURN 240

static void tl_drive(void *w, const TlRow *rows, int count)
{
    u32 mode = rd32(w, 0x68), step = rd32(w, 0x6C);
    int asking = mode == 5 && step == 2 && rd32(w, 0xA8) == 0, n, i;

    if (debug_on()) {
        static u32 last;
        u32 now = mode | (step << 4) | (rd16(w, 0x70) << 8) | (rd16(w, 0x72) << 12) | (rd32(w, 0xA8) << 16)
                  | ((u32)rd8(w, 0x7C) << 24);

        if (now != last) {
            fprintf(stderr, "ui: taglog mode %u step %u leave %u/%u busy %u top %u rows %u at %u\n", mode, step,
                    rd16(w, 0x70), rd16(w, 0x72), rd32(w, 0xA8), rd8(w, 0x7C), rd8(w, 0x7B), g_menu_frame);
            last = now;
        }
    }
    if (rd16(w, 0x70) != 0 || rd16(w, 0x72) != 0) {
        g_tl.want = TL_NONE;            /* the game leaves the list (the text entry, the C-Gear) */
        g_tl.row_sent = 0;
        return;
    }
    if (g_menu_frame - g_tl.tap_at < 10u) {
        return;                         /* the last tap is still the game's to read */
    }
    if (g_tl.want != TL_NONE && !g_tl.row_sent && rd32(w, 0xA8) != 0 && (mode == 2 || (mode == 5 && step == 5))) {
        /* the game shows a message and reads no button until it goes: a touch on the message's window sends it
         * away (BEACON_VIEW_CheckWindowTouch).  The window is columns 16 to 240 of rows 112 to 160 once it is
         * in; this point of it is left of the fourth row and of the arrows, so no state reads it as a row */
        tl_tap(24, 140);
        return;
    }
    switch (g_tl.want) {
    case TL_GREET:
    case TL_CLOSE:
        if (mode == 0) {
            tl_tap(g_tl.want == TL_CLOSE ? TL_BTN_RETURN : TL_BTN_GREET, TL_BTN_Y);
        } else if (asking) {
            tl_tap(TL_BTN_THANK, TL_BTN_Y);
        }
        return;
    case TL_THANK:
        if (g_tl.row_sent && !asking) {
            g_tl.want = TL_NONE;        /* the game took the row: its message says so */
            g_tl.row_sent = 0;
            return;
        }
        for (n = -1, i = 0; i < count; i++) {
            if (tl_id(&rows[i]) == g_tl.want_id) {
                n = i;
                break;
            }
        }
        if (n < 0) {
            if (asking) {
                tl_tap(TL_BTN_THANK, TL_BTN_Y);
            }
            g_tl.want = TL_NONE;
            return;
        }
        if (mode == 0) {
            if (!tl_scroll_to(w, n)) {
                tl_tap(TL_BTN_THANK, TL_BTN_Y);
            }
        } else if (asking && !tl_scroll_to(w, n)) {
            int r = n - (int)rd8(w, 0x7C);

            /* the middle of row r (BEACON_VIEW_HitTestRow: a leaning box from (13 r, 40 r + 5)) */
            tl_tap(105 + 13 * r, 24 + 40 * r);
            g_tl.row_sent = 1;
        }
        return;
    default:
        if (asking) {
            tl_tap(TL_BTN_THANK, TL_BTN_Y);     /* asked who with nobody to thank: back to the list */
        }
        return;
    }
}

static void tl_reset(void *w)
{
    memset(&g_tl, 0, sizeof g_tl);
    g_tl.work = w;
}

/*
 * The profile: what the DS's detail screens show of one passer-by (overlay
 * 216, src/game/ov216/beacon_detail_gra.c BEACON_DETAIL_GRA_SetupSlot and
 * BEACON_DETAIL_GRA_UpdateSlotInfo), read from the record the same way.
 * Its words are a/0/0/2 member 7: 0 "NAME:", 1 "WORK:", 2 "HOBBY:", 3
 * "TIME:", 6 the play time, 7 "FROM:", 9 the two counts' labels, 13 and 14
 * the time the record came (before and after noon), 15 to 20 what the
 * passer-by was doing, by the record's detail type (the screen's table
 * d_021BDDA2: message 15 + type).  A job is the word of the questionnaire
 * answer in member 0x38, a hobby in 0x2B, a country in 0xE7 and its region
 * in the country's own member (NATION_AREA_GetAreaMsgBank).  The sentence
 * is an easy chat one, put into words by the game (PMSI_PARAM_ToString, on
 * the game's thread: it uses the game's heap).
 */
#define TL_DETAIL_BANK 7

extern int   ov010_GAME_BEACON_ACCESSOR_IsDistributionAction(const void *info) MN_WEAK;
extern u8    ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerFirst(const void *info) MN_WEAK;
extern u8    ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerSecond(const void *info) MN_WEAK;
extern u32   ov010_GAME_BEACON_ACCESSOR_GetDetailsType(const void *info) MN_WEAK;
extern u16   ov010_GAME_BEACON_ACCESSOR_GetDetailsMonsNo(const void *info) MN_WEAK;
extern u16   ov010_GAME_BEACON_ACCESSOR_GetDetailsTrainerNo(const void *info) MN_WEAK;
extern u32   NATION_AREA_GetAreaMsgBank(u32 nation) MN_WEAK;
extern u32   TPOKE_DATA_GetRecordField(u32 trainer, u32 field) MN_WEAK;
extern u32   CURSOR_MOVE_GetTableGroup(u32 look) MN_WEAK;
extern void *PMSI_PARAM_ToString(const void *sentence, unsigned int heapId) MN_WEAK;
extern void  STRBUF_Delete(void *strbuf) MN_WEAK;
extern u32   ov021_FIELDMAP_GetHeapId(void *fieldMap) MN_WEAK;

/* The chosen passer-by's sentence, made once for a record. */
static struct {
    u8 pms[8];              /* the sentence it is of (GameBeaconPms) */
    void *fm;
    char text[120];
    int ok;
    volatile int busy;
} g_tl_pms;

static void tl_pms_make(void *arg)
{
    void *sb;

    (void)arg;
    g_tl_pms.text[0] = '\0';
    if (PMSI_PARAM_ToString != NULL && ov021_FIELDMAP_GetHeapId != NULL && STRBUF_GetChars != NULL
        && STRBUF_GetLength != NULL && g_tl_pms.fm != NULL) {
        sb = PMSI_PARAM_ToString(g_tl_pms.pms, ov021_FIELDMAP_GetHeapId(g_tl_pms.fm));
        if (sb != NULL) {
            (void)ui_strbuf_utf8(sb, g_tl_pms.text, (int)sizeof g_tl_pms.text, 0);
            if (STRBUF_Delete != NULL) {
                STRBUF_Delete(sb);
            }
        }
    }
    g_tl_pms.ok = 1;
    g_tl_pms.busy = 0;
}

static const char *tl_sentence(void *w, const TlRow *r)
{
    u8 pms[8];
    u32 bits = (u32)(r->info[0x48] | (r->info[0x49] << 8));

    /* GAME_BEACON_ACCESSOR_GetDetailsPms: the type in bits 8 to 10, the sentence in 11 to 15 */
    pms[0] = (u8)((bits >> 8) & 7u);
    pms[1] = 0;
    pms[2] = (u8)(bits >> 11);
    pms[3] = 0;
    memcpy(pms + 4, r->info + 0x4A, 4);
    if (g_tl_pms.busy) {
        return "";
    }
    if (!g_tl_pms.ok || memcmp(pms, g_tl_pms.pms, 8) != 0) {
        memcpy(g_tl_pms.pms, pms, 8);
        g_tl_pms.fm = rdp(w, 0x08);
        g_tl_pms.ok = 0;
        g_tl_pms.busy = 1;
        if (!eidos_ui_game_call(tl_pms_make, NULL)) {
            g_tl_pms.busy = 0;
        }
        return "";
    }
    return g_tl_pms.text;
}

/* A word of the detail screen's bank with no colon at its end (a label of a row here). */
static const char *tl_label(u32 idx, char *out, int max)
{
    int n;

    (void)ui_bank_text(2, TL_DETAIL_BANK, idx, out, max, UI_TEXT_LINES, NULL);
    n = (int)strlen(out);
    while (n > 0 && (out[n - 1] == ':' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    return out;
}

/* What the passer-by was doing: the detail screen's second line. */
static void tl_doing(const TlRow *r, char *out, int max)
{
    u32 type = ov010_GAME_BEACON_ACCESSOR_GetDetailsType != NULL ? ov010_GAME_BEACON_ACCESSOR_GetDetailsType(r->info) : 5u;
    char a[64] = "", b[64] = "";
    const char *slots[2];

    slots[0] = a;
    slots[1] = b;
    if (type <= 1 && ov010_GAME_BEACON_ACCESSOR_GetDetailsMonsNo != NULL) {
        ui_species_name(ov010_GAME_BEACON_ACCESSOR_GetDetailsMonsNo(r->info), a, (int)sizeof a);
    } else if (type == 2 && ov010_GAME_BEACON_ACCESSOR_GetDetailsTrainerNo != NULL && TPOKE_DATA_GetRecordField != NULL) {
        u32 t = ov010_GAME_BEACON_ACCESSOR_GetDetailsTrainerNo(r->info);

        /* BEACON_DETAIL_GRA_SetNameSlots: the trainer's class (member 0xBF) and name (member 0xBE) */
        (void)ui_bank_text(2, 0xBF, TPOKE_DATA_GetRecordField(t, 1) & 0xFFu, a, (int)sizeof a, UI_TEXT_LINES, NULL);
        (void)ui_bank_text(2, 0xBE, t, b, (int)sizeof b, UI_TEXT_LINES, NULL);
    } else if (type >= 5) {
        u32 zone = (tl_w(r, 0x04) >> 17) & 0x3FFu;

        if (zone >= 427u) {
            zone = 317u;
        }
        if (ZONEDATA_GetPlaceNameId != NULL) {
            (void)ui_bank_text(2, 0x59, ZONEDATA_GetPlaceNameId(zone), a, (int)sizeof a, UI_TEXT_LINES, NULL);
        }
    }
    /* (with the game's own line breaks: the Italian line is two) */
    ui_game_text_fill(2, TL_DETAIL_BANK, 15u + (type > 5u ? 5u : type), slots, 2, out, max);
}

extern void *bw_dsref_ov032_d_021F3541 MN_WEAK;     /* the palette row of each of the sixteen looks */

/* The passer-by's look: one of eight a sex (GAME_BEACON_ACCESSOR_GetTrainerAppearance). */
static int tl_look(const TlRow *r)
{
    return (int)((tl_w(r, 0x0C) >> 6) & 7u) + ((r->info[3] & 0x80u) ? 8 : 0);
}

/* Their small picture, the one of the game's row (BEACON_VIEW_LoadEntryPanel). */
static const UiImage *tl_icon(const TlRow *r)
{
    int look = tl_look(r);

    if (&bw_dsref_ov032_d_021F3541 == NULL || bw_dsref_ov032_d_021F3541 == NULL) {
        return NULL;
    }
    return ui_beacon_icon(look, ((const u8 *)bw_dsref_ov032_d_021F3541)[look] & 15);
}

/* The Town Map as the detail screen shows it (from its row 16 down), at `num` quarters of its size: made once,
 * each pixel the mean of the part of the map it covers. */
#define TL_MAP_TOP 16

static const UiImage *tl_map(int num)
{
    static u8 *rgba;
    static const u8 *src;
    static int have;
    static UiImage im;
    const UiImage *m = ui_town_map();
    int w, h, x, y, sx, sy;

    if (m == NULL || m->h <= TL_MAP_TOP) {
        return NULL;
    }
    if (rgba != NULL && src == m->rgba && have == num) {
        return &im;
    }
    w = m->w * num / 4;
    h = (m->h - TL_MAP_TOP) * num / 4;
    free(rgba);
    rgba = (u8 *)malloc((size_t)w * (size_t)h * 4u);
    if (rgba == NULL) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            u32 sum[3] = { 0, 0, 0 };

            for (sy = 0; sy < 4; sy++) {
                for (sx = 0; sx < 4; sx++) {
                    int px = (x * 16 + sx * 4 + 2) / (num * 4), py = TL_MAP_TOP + (y * 16 + sy * 4 + 2) / (num * 4);
                    const u8 *p;

                    px = px < m->w ? px : m->w - 1;
                    py = py < m->h ? py : m->h - 1;
                    p = m->rgba + ((size_t)py * (size_t)m->w + (size_t)px) * 4u;
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                }
            }
            rgba[((size_t)y * (size_t)w + (size_t)x) * 4u] = (u8)(sum[0] / 16u);
            rgba[((size_t)y * (size_t)w + (size_t)x) * 4u + 1u] = (u8)(sum[1] / 16u);
            rgba[((size_t)y * (size_t)w + (size_t)x) * 4u + 2u] = (u8)(sum[2] / 16u);
            rgba[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] = 255;
        }
    }
    src = m->rgba;
    have = num;
    im.w = w;
    im.h = h;
    im.rgba = rgba;
    return &im;
}

/* The Town Map with the model's passer-by on it: UiTagLog.map, for the styles' pages and eidos's own. */
static int tl_map_draw(EidosUiCtx *c, const UiTagLog *model, int x, int y, int rw, int rh, u32 edge)
{
    /* the detail screen's mark beside the passer-by, by the record's detail type (d_021BDDA2's third column) */
    static const u8 mark_of[6] = { 1, 1, 2, 2, 2, 0 };
    const TlRow *r = (const TlRow *)model->map_of;
    int num = (rw >= 192 && rh >= 114) ? 3 : 2, mx, sx = 0, sy = 0, hh, spot, top = 0;
    const UiImage *m = tl_map(num), *ic;
    u32 zone, root, type;
    EidosUiRect saved;

    if (r == NULL || m == NULL || rw < m->w || rh < 36) {
        return 0;
    }
    zone = (tl_w(r, 0x04) >> 17) & 0x3FFu;
    root = tl_w(r, 0x08) >> 22;
    hh = m->h < rh ? m->h : rh;
    mx = x + (rw - m->w) / 2;
    spot = zone < 427u && ui_town_map_spot(root, &sx, &sy);
    if (spot) {
        /* BEACON_DETAIL_GRA_UpdateSlotInfo: the place, kept inside the screen */
        sy = ui_clamp(sy - TL_MAP_TOP, 32, 152) * num / 4;
        sx = ui_clamp(sx, 16, 240) * num / 4;
    }
    if (hh < m->h) {
        /* a room shorter than the map: the part of it round the passer-by (its middle when they have no place) */
        top = ui_clamp((spot ? sy : m->h / 2) - hh / 2, 0, m->h - hh);
    }
    ui_fill(c, mx - 1, y - 1, m->w + 2, hh + 2, edge, 255);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, mx, y, m->w, hh);
    ui_image(c, mx, y - top, m, 1);
    if (spot) {
        sx = mx + sx;
        sy = y - top + sy;
        ic = tl_icon(r);
        if (ic != NULL) {
            ui_image(c, sx - ic->w / 2, sy - ic->h / 2, ic, 1);
        }
        type = ov010_GAME_BEACON_ACCESSOR_GetDetailsType != NULL ? ov010_GAME_BEACON_ACCESSOR_GetDetailsType(r->info) : 5u;
        if (type < 6u && mark_of[type] != 0) {
            const UiImage *mk = ui_beacon_mark(mark_of[type] - 1);

            if (mk != NULL) {
                ui_image(c, sx - 24 * num / 4 - mk->w / 2, sy - mk->h / 2, mk, 1);
            }
        }
    }
    ui_pop(c, 0, 0, &saved);
    return hh;
}

/* The model's words, kept from a frame's fill to its drawing. */
static struct {
    char name[UI_TAGLOG_ROWS][40], greet[UI_TAGLOG_ROWS][48];
    char people[48], total[48];
    char label[5][48], value[5][96], sentence[128];
    char count_label[2][64], count_value[2][16], came[64], doing[96];
    char own_greeting[48], own_value[2][16];
} g_tl_text;

static void tl_one_line(char *s)
{
    for (; *s != '\0'; s++) {
        if (*s == '\n') {
            *s = ' ';
        }
    }
}

/* The model's words before a passer-by is read into it: none is NULL, and the two counts have their labels
 * (the detail screen's message 9, two lines), which a style shows for the player's own counts too. */
static void tl_fill_blank(UiTagLog *m)
{
    static const char none[] = "";
    char two[130], *nl;
    int i;

    for (i = 0; i < 5; i++) {
        m->label[i] = m->value[i] = none;
    }
    m->sentence = m->came = m->doing = m->news = none;
    (void)ui_bank_text(2, TL_DETAIL_BANK, 9, two, (int)sizeof two, UI_TEXT_LINES, NULL);
    nl = strchr(two, '\n');
    if (nl != NULL) {
        *nl++ = '\0';
    }
    snprintf(g_tl_text.count_label[0], sizeof g_tl_text.count_label[0], "%s", two);
    snprintf(g_tl_text.count_label[1], sizeof g_tl_text.count_label[1], "%s", nl != NULL ? nl : "");
    for (i = 0; i < 2; i++) {
        m->count_label[i] = g_tl_text.count_label[i];
        m->count_value[i] = none;
    }
}

/* The chosen passer-by into the model, the way the detail screen reads the record. */
static void tl_fill_profile(UiTagLog *m, void *w, const TlRow *r)
{
    char a[64], b[64];
    const char *slots[4];
    u32 wc = tl_w(r, 0x0C), q, hour = r->time >> 8;
    int i, rank = tl_rank(r);

    m->has_profile = 1;
    m->map_of = r;
    for (i = 0; i < 5; i++) {
        m->label[i] = tl_label(i < 4 ? (u32)i : 7u, g_tl_text.label[i], (int)sizeof g_tl_text.label[i]);
        m->value[i] = g_tl_text.value[i];
        g_tl_text.value[i][0] = '\0';
    }
    tl_chars(r, 0x12, 7, g_tl_text.value[0], (int)sizeof g_tl_text.value[0]);
    q = ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerSecond != NULL
        ? ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerSecond(r->info) : 255u;
    if (q != 255u) {
        (void)ui_bank_text(2, 0x38, q, g_tl_text.value[1], (int)sizeof g_tl_text.value[1], UI_TEXT_LINES, NULL);
    }
    q = ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerFirst != NULL
        ? ov010_GAME_BEACON_ACCESSOR_GetQuestionnaireAnswerFirst(r->info) : 255u;
    if (q != 255u) {
        (void)ui_bank_text(2, 0x2B, q, g_tl_text.value[2], (int)sizeof g_tl_text.value[2], UI_TEXT_LINES, NULL);
    }
    snprintf(a, sizeof a, "%u", (wc >> 16) & 0x3FFu);
    snprintf(b, sizeof b, "%02u", wc >> 26);
    slots[0] = slots[1] = "";
    slots[2] = a;
    slots[3] = b;
    ui_game_text_fill(2, TL_DETAIL_BANK, 6, slots, 4, g_tl_text.value[3], (int)sizeof g_tl_text.value[3]);
    {
        /* the country, and its region when the record names one (the screen's message 8 has them on two lines) */
        u32 nation = r->info[1], area = r->info[2], bank;

        a[0] = b[0] = '\0';
        (void)ui_bank_text(2, 0xE7, nation, a, (int)sizeof a, UI_TEXT_LINES, NULL);
        bank = NATION_AREA_GetAreaMsgBank != NULL ? NATION_AREA_GetAreaMsgBank(nation) : 0u;
        if (bank != 0u && area != 0u) {
            (void)ui_bank_text(2, (int)bank, area, b, (int)sizeof b, UI_TEXT_LINES, NULL);
        }
        snprintf(g_tl_text.value[4], sizeof g_tl_text.value[4], "%s%s%s", a, b[0] != '\0' ? ", " : "", b);
    }
    snprintf(g_tl_text.sentence, sizeof g_tl_text.sentence, "%s", tl_sentence(w, r));
    tl_one_line(g_tl_text.sentence);
    m->sentence = g_tl_text.sentence;
    /* the detail screen's order (BEACON_DETAIL_GRA_SetupSlot, message 10): the first count, under "times
     * thanked", is the 17 bits at 0x08 of the record, the second, "people passed by", the 17 bits at 0x04 */
    snprintf(g_tl_text.count_value[0], sizeof g_tl_text.count_value[0], "%u", tl_w(r, 0x08) & 0x1FFFFu);
    snprintf(g_tl_text.count_value[1], sizeof g_tl_text.count_value[1], "%u", tl_w(r, 0x04) & 0x1FFFFu);
    for (i = 0; i < 2; i++) {
        m->count_value[i] = g_tl_text.count_value[i];
    }
    snprintf(a, sizeof a, "%u", hour);
    snprintf(b, sizeof b, "%02u", r->time & 0xFFu);
    slots[0] = a;
    slots[1] = b;
    ui_game_text_fill(2, TL_DETAIL_BANK, 13u + hour / 12u, slots, 2, g_tl_text.came, (int)sizeof g_tl_text.came);
    m->came = g_tl_text.came;
    tl_doing(r, g_tl_text.doing, (int)sizeof g_tl_text.doing);
    m->doing = g_tl_text.doing;
    m->picture = CURSOR_MOVE_GetTableGroup != NULL ? ui_trainer_front((u16)CURSOR_MOVE_GetTableGroup((u32)tl_look(r)))
                                                 : NULL;
    m->rank_mark = rank != 0 ? ui_beacon_mark(rank + 1) : NULL;
}

/* The player's own greeting and counts (the record the game sends, GAME_BEACON_BuildMyInfo), read again now and
 * then: the greeting changes in the text entry, the counts as people pass. */
extern void GAME_BEACON_BuildMyInfo(void *info, void *gameData) MN_WEAK;

static void tl_fill_own(UiTagLog *m, void *w)
{
    static TlRow own;
    static void *of;
    static u32 at;

    m->own_title = ui_tr("YOUR GREETING");
    m->own_greeting = g_tl_text.own_greeting;
    m->own_value[0] = g_tl_text.own_value[0];
    m->own_value[1] = g_tl_text.own_value[1];
    if (GAME_BEACON_BuildMyInfo == NULL || rdp(w, 0x04) == NULL) {
        g_tl_text.own_greeting[0] = g_tl_text.own_value[0][0] = g_tl_text.own_value[1][0] = '\0';
        return;
    }
    if (of != w || g_menu_frame - at >= 120u) {
        GAME_BEACON_BuildMyInfo(own.info, rdp(w, 0x04));
        of = w;
        at = g_menu_frame;
        tl_chars(&own, 0x20, 8, g_tl_text.own_greeting, (int)sizeof g_tl_text.own_greeting);
        snprintf(g_tl_text.own_value[0], sizeof g_tl_text.own_value[0], "%u", tl_w(&own, 0x08) & 0x1FFFFu);
        snprintf(g_tl_text.own_value[1], sizeof g_tl_text.own_value[1], "%u", tl_w(&own, 0x04) & 0x1FFFFu);
    }
}

/* ---- eidos's own page (Kosmos): two panels, the list and the profile ---- */

static void tl_fact(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value)
{
    int lw = ui_text(c, x, y, label, UI_GREY, UI_INK, UI_FONT_LARGE, 1) - x;

    ui_taglog_value(c, x + w, y, w - lw - 6, value, UI_WHITE, UI_INK);
    ui_fill(c, x - 2, y + 14, w + 4, 1, UI_EDGE, 255);
}

static void taglog_kosmos(EidosUiCtx *c, UiTagLog *m)
{
    const int rh = 30, gap = 3, lw = 204, pw = 66;
    int cw = c->canvas->w - c->safe_l - c->safe_r, ch = c->canvas->h, kw, x, y, h, i, n, narrow, card_only;
    char head[100];

    kw = cw >= 600 ? 236 : 222;
    /* a window with no room for the profile beside the list: the list alone, and the profile in its place
     * while a passer-by is looked at (a sheet's keys: A brings it, B takes it away) */
    narrow = cw < lw + 8 + kw + 8;
    card_only = narrow && m->slide >= 128 && m->has_profile;
    if (narrow) {
        m->sheet_style = 1;
        kw = cw - 8 < 236 ? cw - 8 : 236;
    }
    x = c->safe_l + (cw - (narrow ? (card_only ? kw : lw) : lw + 8 + kw)) / 2;
    y = 24;
    h = ch - ui_bar_h(c) - 8 - y;
    m->shown = ui_clamp((h - 24 - 26) / (rh + gap), 1, UI_TAGLOG_ROWS);
    n = m->nrows < m->shown ? m->nrows : m->shown;

    if (!card_only) {
        /* the list */
        ui_panel(c, x, y, lw, h, CUT_DEF, 10, 0x060E1Au, 0x103C5Au, 245);
        snprintf(head, sizeof head, "%s   %s", m->people, m->total);
        ui_header(c, x + 4, y + 4, lw - 8, m->title, NULL, head, UI_CYAN);
        for (i = 0; i < n; i++) {
            UiTagLogRow *r = &m->row[i];
            int sel = i == m->sel, k;
            EidosUiRect saved;

            r->box.x = x + 6;
            r->box.y = y + 24 + i * (rh + gap);
            r->box.w = lw - 12 - (m->count > m->shown ? 5 : 0);
            r->box.h = rh;
            ACC_HOOK(acc_drawn_row, c->ox + r->box.x, c->oy + r->box.y, r->box.w, rh, sel);
            ui_panel(c, r->box.x, r->box.y, r->box.w, rh, CUT_DEF, 3, sel ? UI_CYAN2 : UI_BODY2,
                     sel ? UI_CYAN : (i == m->hover ? UI_EDGE2 : UI_EDGE), 255);
            ui_fill(c, r->box.x + 3, r->box.y + 3, 26, rh - 6, UI_RAW(r->colour), 255);
            if (r->icon != NULL) {
                ui_push(c, 0, 0, &saved);
                ui_clip(c, r->box.x + 3, r->box.y + 3, 26, rh - 6);
                ui_image(c, r->box.x + 3 + (26 - r->icon->w) / 2, r->box.y + rh - 3 - r->icon->h, r->icon, 1);
                ui_pop(c, 0, 0, &saved);
            }
            ui_text(c, r->box.x + 35, r->box.y + 2, r->name, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
            ui_text(c, r->box.x + 35, r->box.y + rh - 15, r->greeting, sel ? UI_WHITE : UI_GREY, UI_INK, UI_FONT_LARGE, 1);
            for (k = 0; k < 5; k++) {
                ui_fill(c, r->box.x + r->box.w - 5 - 5 * 6 + k * 6, r->box.y + 6, 4, 4, k >= 5 - r->rank ? UI_CYAN : UI_EDGE,
                        255);
            }
        }
        if (m->count > m->shown) {
            ui_scrollbar(c, x + lw - 9, y + 24, m->shown * (rh + gap) - gap, m->first, m->shown, m->count, UI_CYAN);
        }
        ui_fill(c, x + 6, y + h - 26, lw - 12, 1, UI_EDGE, 255);
        ui_taglog_news(c, x + 10, y + h - 24, lw - 20, m->news, UI_CYAN, UI_INK);
    }

    /* the chosen passer-by's profile */
    if (!narrow || card_only) {
        int kx = narrow ? x : x + lw + 8, fx = kx + 10, fw = kw - 20 - pw - 6, fy = y + 24, yy;

        ui_panel(c, kx, y, kw, h, CUT_DEF, 10, 0x060E1Au, 0x103C5Au, 245);
        ui_header(c, kx + 4, y + 4, kw - 8, m->profile_title, NULL, NULL, UI_CYAN);
        if (!m->has_profile) {
            return;
        }
        /* the whole picture in a round field, as the trainer card has the player's, and the research rank's
         * mark (the detail screen's) at its foot */
        {
            int cx = kx + kw - 10 - pw / 2, cy = fy + 36;
            EidosUiRect saved;

            ui_ellipse(c, cx - 33, cy - 33, 66, 66, UI_BODY2, UI_EDGE, 255);
            if (m->picture != NULL) {
                ui_push(c, 0, 0, &saved);
                ui_clip(c, kx + 2, y + 22, kw - 4, 80);
                ui_image(c, cx - m->picture->w / 2, cy + 33 - m->picture->h, m->picture, 1);
                ui_pop(c, 0, 0, &saved);
            }
            if (m->rank_mark != NULL) {
                ui_image(c, cx + 33 - m->rank_mark->w, cy + 33 - m->rank_mark->h, m->rank_mark, 1);
            }
        }
        for (i = 0; i < 5; i++) {
            tl_fact(c, fx, fy + i * 15, fw, m->label[i], m->value[i]);
        }
        yy = fy + 78;
        ui_text(c, fx, yy, m->sentence, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
        yy += 17;
        for (i = 0; i < 2; i++) {
            ui_text(c, fx, yy + i * 11, m->count_label[i], UI_GREY, UI_INK, UI_FONT_SMALL, 1);
            ui_text(c, kx + kw - 10 - ui_text_w(m->count_value[i], UI_FONT_SMALL), yy + i * 11, m->count_value[i],
                    UI_WHITE, UI_INK, UI_FONT_SMALL, 1);
        }
        yy += 24;
        ui_fill(c, fx - 2, yy, kw - 16, 1, UI_EDGE, 255);
        yy += 3;
        ui_text(c, fx, yy, m->came, UI_CYAN, UI_INK, UI_FONT_SMALL, 1);
        yy += 15 + 11 * ui_taglog_lines(c, fx, yy + 11, m->doing, UI_LIGHT, UI_INK, UI_FONT_SMALL, 11, 0);
        (void)m->map(c, m, kx + 8, yy, kw - 16, y + h - 8 - yy, UI_CYAN);
    }
}

/* ---- the page a theme draws whole ---- */

static UiTagLogPage g_tl_page;

/* Where the passer-by is on the map, and the mark beside them there (the detail screen's, by the record's detail type). */
static void tl_place(const TlRow *r, int *x, int *y, const UiImage **mark)
{
    static const u8 mark_of[6] = { 1, 1, 2, 2, 2, 0 };
    const u32 zone = r != NULL ? (tl_w(r, 0x04) >> 17) & 0x3FFu : 427u;
    u32 type;

    *x = UI_NO_VALUE;
    *y = 0;
    *mark = NULL;
    if (zone >= 427u || !ui_town_map_spot(tl_w(r, 0x08) >> 22, x, y)) {
        *x = UI_NO_VALUE;
        return;
    }
    *x = ui_clamp(*x, 16, 240);
    *y = ui_clamp(*y, 32 + TL_MAP_TOP, 152 + TL_MAP_TOP);
    type = ov010_GAME_BEACON_ACCESSOR_GetDetailsType != NULL ? ov010_GAME_BEACON_ACCESSOR_GetDetailsType(r->info) : 5u;
    if (type < 6u && mark_of[type] != 0) {
        *mark = ui_beacon_mark(mark_of[type] - 1);
    }
}

/* The theme's page from the same model; it answers with the rows it has room for and whether the profile is a sheet. */
static void taglog_page(EidosUiCtx *c, const EidosUiFrame *in, UiTagLog *t)
{
    UiTagLogPage *m = &g_tl_page;
    static char clock[8];
    static u32 seen, opened;
    int i, on_list;

    if (in->frame - seen > 2u) {
        memset(m, 0, sizeof *m);
        opened = in->frame;
    }
    seen = in->frame;
    on_list = m->sheet && !g_tl.sheet && t->has_profile;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, t->title, "", clock, (int)sizeof clock);
    m->people = t->people;
    m->total = t->total;
    m->news = t->news;
    m->n = ui_min(t->nrows, UI_TAG_ROWS);
    m->first = t->first;
    m->count = t->count;
    m->cur = t->sel;
    memset(m->row, 0, sizeof m->row);
    for (i = 0; i < m->n; i++) {
        m->row[i].name = t->row[i].name;
        m->row[i].greeting = t->row[i].greeting;
        m->row[i].rgb = t->row[i].colour;
        m->row[i].face = t->row[i].icon;
        m->row[i].rank = t->row[i].rank;
        m->row[i].hover = i == t->hover;
    }
    m->has_profile = t->has_profile;
    m->profile_title = t->profile_title;
    for (i = 0; i < UI_TAG_FACTS; i++) {
        /* (the words stay without a passer-by) */
        m->fact[i].label = t->has_profile ? t->label[i] : tl_label(i < 4 ? (u32)i : 7u, g_tl_text.label[i], (int)sizeof g_tl_text.label[i]);
        m->fact[i].value = t->value[i];
    }
    m->sentence = t->sentence;
    m->came = t->came;
    m->doing = t->doing;
    for (i = 0; i < 2; i++) {
        m->count_of[i].label = t->count_label[i];
        m->count_of[i].value = t->count_value[i];
        m->own_count[i] = t->own_value[i];
    }
    m->picture = t->picture;
    m->rank_mark = t->rank_mark;
    m->map = ui_town_map();
    tl_place((const TlRow *)t->map_of, &m->map_x, &m->map_y, &m->doing_mark);
    m->own_title = t->own_title;
    m->own_greeting = t->own_greeting;
    m->slide = t->slide;
    m->hints.n = 0;
    m->hints.right = "";
    ui_page_hint(&m->hints, "A", on_list ? ui_tr("Profile") : ui_tr("Thank"));
    m->hints.hint[0].off = t->count == 0;
    ui_page_hint(&m->hints, "Y", ui_tr("Message"));
    ui_page_hint(&m->hints, "B", ui_tr("Back"));
    if (t->strip) {
        ui_page_hint(&m->hints, "Arrows", ui_tr("Person"));
    }
    m->sheet = m->strip = 0;
    ui_theme_pages()->tag_log(c, m);
    t->shown = m->shown;
    t->sheet_style = m->sheet;
    t->strip = m->strip;
}

int eidos_ui_taglog(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *w)
{
    static TlRow rows[TL_MAX];
    static UiTagLog m;
    static const char *const hints[] = { "A", "Thank", "Y", "Message", "B", "Back" };
    static const char *const hints_list[] = { "A", "Profile", "Y", "Message", "B", "Back" };
    const UiThemeOps *th = ui_theme_active();
    const int paged = UI_THEME_PAGE(tag_log);
    int count, i, hit, shown = g_tl.shown > 0 ? g_tl.shown : 4, clicked = -1, in_list;
    char num[16];
    const char *slots[1];
    u32 edge;

    if (!MN_GAME || w == NULL || !bw_overlay_is_loaded(TL_OVERLAY_ID)) {
        return 0;
    }
    for (i = 0; i < 5; i++) {
        if (rdp(w, 0xC0u + (u32)i * 0x10u) != NULL) {
            return 0;                   /* a Pass Power question: the game's own buttons answer it */
        }
    }
    if (rd32(w, 0x68) == 4) {
        return 0;                       /* the Pass Powers button's own steps */
    }
    g_menu_frame = in->frame;
    if (w != g_tl.work || g_menu_frame - g_tl.seen > 8u) {
        tl_reset(w);                /* a new view, or the same address after the page was away */
    }
    g_tl.seen = g_menu_frame;
    count = tl_read(w, rows);

    /* the cursor stays on its passer-by as the list moves down under a new one */
    if (g_tl.sel_ok && count > 0 && (g_tl.sel >= count || tl_id(&rows[g_tl.sel]) != g_tl.sel_id)) {
        for (i = 0; i < count; i++) {
            if (tl_id(&rows[i]) == g_tl.sel_id) {
                g_tl.sel = i;
                break;
            }
        }
    }
    edge = eidos_ui_keys_pressed();
    eidos_ui_take_keys(BW_KEY_GAME);
    if (edge & (BW_KEY_UP | (g_tl.strip ? BW_KEY_LEFT : 0u))) {
        g_tl.sel--;
    }
    if (edge & (BW_KEY_DOWN | (g_tl.strip ? BW_KEY_RIGHT : 0u))) {
        g_tl.sel++;
    }
    /* the rows as the style last drew them: the pointer's targets */
    memset(&m, 0, sizeof m);
    tl_fill_blank(&m);
    m.map = tl_map_draw;
    m.hover = -1;
    for (i = 0; i < g_tl.nbox && g_tl.top + i < count; i++) {
        int st = ui_spot_hit(&g_tl.spot[i]);

        if (st & EIDOS_UI_HOVER) {
            m.hover = i;
        }
        if (st & EIDOS_UI_CLICK) {
            clicked = g_tl.top + i;
        }
        if (g_tl.spot[i].r.w > 0) {
            int wheel = eidos_ui_wheel(ui_spot_box(&g_tl.spot[i]));

            if (wheel != 0) {
                g_tl.sel -= wheel;
            }
        }
    }
    if (clicked >= 0) {
        g_tl.sel = clicked;
    }
    g_tl.sel = count > 0 ? ui_clamp(g_tl.sel, 0, count - 1) : 0;
    if (g_tl.sel < g_tl.top) {
        g_tl.top = g_tl.sel;
    }
    if (g_tl.sel >= g_tl.top + shown) {
        g_tl.top = g_tl.sel - shown + 1;
    }
    g_tl.top = ui_clamp(g_tl.top, 0, count > shown ? count - shown : 0);
    if (count > 0) {
        g_tl.sel_id = tl_id(&rows[g_tl.sel]);
        g_tl.sel_ok = 1;
    }

    /* the game's message: it shows for as long as the game's own strip does */
    {
        char now[240];
        u32 step = rd32(w, 0x68) == 5 ? rd32(w, 0x6C) : 0;

        tl_strbuf(rdp(w, 0x120), now, (int)sizeof now);
        if (now[0] != '\0' && (strcmp(now, g_tl.news) != 0 || (step == 5 && g_tl.last_step != 5))) {
            snprintf(g_tl.news, sizeof g_tl.news, "%s", now);
            g_tl.news_at = g_menu_frame;
        }
        g_tl.last_step = step;
    }

    /* the model */
    m.title = ui_tr("TAG LOG");
    m.profile_title = ui_tr("PASSER-BY");
    snprintf(num, sizeof num, "%u", rd8(w, 0x7B));
    slots[0] = num;
    m.people = g_tl_text.people;
    ui_game_text_fill(2, TL_BANK, 0, slots, 1, g_tl_text.people, (int)sizeof g_tl_text.people);
    snprintf(num, sizeof num, "%u", rd32(w, 0x2D4));
    m.total = g_tl_text.total;
    ui_game_text_fill(2, TL_BANK, 1, slots, 1, g_tl_text.total, (int)sizeof g_tl_text.total);
    m.news = (g_tl.news[0] != '\0' && g_menu_frame - g_tl.news_at < 150u) ? g_tl.news : "";
    m.first = g_tl.top;
    m.count = count;
    m.sel = count > 0 ? g_tl.sel - g_tl.top : -1;
    for (i = 0; i < UI_TAGLOG_ROWS && g_tl.top + i < count; i++) {
        const TlRow *r = &rows[g_tl.top + i];

        tl_chars(r, 0x12, 7, g_tl_text.name[i], (int)sizeof g_tl_text.name[i]);
        tl_chars(r, 0x20, 8, g_tl_text.greet[i], (int)sizeof g_tl_text.greet[i]);
        m.row[i].name = g_tl_text.name[i];
        m.row[i].greeting = g_tl_text.greet[i];
        m.row[i].colour = tl_colour(r);
        m.row[i].icon = tl_icon(r);
        m.row[i].rank = tl_rank(r);
    }
    m.nrows = i;
    if (m.hover >= m.nrows) {
        m.hover = -1;
    }
    /* (a distribution's record has no profile: the game refuses its detail, BEACON_VIEW_UpdateListTouch) */
    if (count > 0 && (ov010_GAME_BEACON_ACCESSOR_IsDistributionAction == NULL
                      || !ov010_GAME_BEACON_ACCESSOR_IsDistributionAction(rows[g_tl.sel].info))) {
        tl_fill_profile(&m, w, &rows[g_tl.sel]);
    }
    tl_fill_own(&m, w);

    /* a style's sheet: in while a passer-by is looked at */
    if (!m.has_profile || !g_tl.sheet_style) {
        g_tl.sheet = 0;
    }
    if (clicked >= 0 && g_tl.sheet_style && m.has_profile) {
        g_tl.sheet = 1;
    }
    g_tl.slide = ui_clamp(g_tl.slide + (g_tl.sheet ? 40 : -40), 0, 256);
    m.slide = g_tl.slide;

    view->blur = 1;
    if (paged) {
        view->sharp = 1;
        taglog_page(c, in, &m);
    } else if (th != NULL && th->taglog != NULL) {
        th->taglog(c, &m);
    } else {
        taglog_kosmos(c, &m);
    }
    g_tl.shown = ui_clamp(m.shown, 1, UI_TAGLOG_ROWS);
    g_tl.sheet_style = m.sheet_style;
    g_tl.strip = m.strip;
    g_tl.nbox = m.nrows < g_tl.shown ? m.nrows : g_tl.shown;
    for (i = 0; i < g_tl.nbox; i++) {
        memset(&g_tl.spot[i], 0, sizeof g_tl.spot[i]);
        g_tl.spot[i].r = m.row[i].box;
        if (paged) {
            g_tl.spot[i] = g_tl_page.row[i].spot;
        }
    }

    /* keys: with a sheet, A on the list brings the profile in and B takes it out again */
    in_list = g_tl.sheet_style && !g_tl.sheet && m.has_profile;
    hit = paged ? ui_page_hints_tapped(&g_tl_page.hints) : menu_hint_bar(c, in, in_list ? hints_list : hints, 3);
    if (count > 0 && ((edge & BW_KEY_A) || hit == 0)) {
        if (in_list) {
            g_tl.sheet = 1;
        } else if (g_tl.want == TL_NONE) {
            g_tl.want = TL_THANK;
            g_tl.want_id = g_tl.sel_id;
            g_tl.row_sent = 0;
        }
    }
    if (((edge & BW_KEY_Y) || hit == 1) && g_tl.want == TL_NONE) {
        g_tl.want = TL_GREET;
    }
    if ((edge & BW_KEY_B) || hit == 2 || eidos_ui_right_click()) {
        if (g_tl.sheet_style && g_tl.sheet) {
            g_tl.sheet = 0;
        } else if (g_tl.want == TL_THANK && !g_tl.row_sent) {
            g_tl.want = TL_NONE;        /* a thank not given yet is given up (tl_drive answers the game's "who?") */
        } else {
            g_tl.want = TL_CLOSE;       /* (after a thank the game has taken: once its message is gone) */
            g_tl.row_sent = 0;
        }
    }
    tl_drive(w, rows, count);
    return 1;
}
