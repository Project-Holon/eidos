/*
 * games/bw2/ui/sets/battle/films.c -- the lists of films at Pokestar
 * Studios: the scripts that can be filmed (overlay 322, pkwd_book.c), what
 * the theater's eight screens show, to watch one or to take it off
 * (overlay 323, pkwd_selectscreen.c), and the records of those that were
 * made (overlay 325, pkwd_record_monitor.c).
 *
 * They are the page of a film that is being made (UI_BTL_STORY): the film's
 * poster at the left, the list on the paper with what the chosen one is
 * about.  The cursor, the choice of what to do and the details are the page's
 * own; what is chosen is written where the game's own menu writes it, on the
 * game's thread.
 */
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "key_move.h"

#define WEAK __attribute__((weak))
#define PURPLE 0xC573FFu                /* reel.c's */
#define OV_BOOK    322
#define OV_SCREENS 323
#define OV_RECORDS 325
#define ROWS       7                    /* films in the list at a time */
#define FILMS      41

/* text: a/0/0/2 */
#define OWN(bank)   (0x4000 | (bank))
#define BANK_FILMS  0x162
#define BANK_COSTAR 0xB4
#define BANK_PLACES 0x6D
#define PLACE_STUDIOS 120u
#define L_PLOT      0u                  /* and on, by the film */
#define L_NAME      42u
#define L_MISSION   83u
#define L_TITLE     124u
#define L_PLOT_L    125u
#define L_MISSION_L 126u
#define L_SCRIPT    127u
#define L_CAST      129u
#define L_ITEM_L    130u
#define L_ABILITY_L 131u
#define L_ROLE      143u
#define L_ASK_FILM  144u                /* its answers: 145, 146, 147 */
#define L_ASK_WATCH 148u
#define L_ASK_OFF   149u
#define L_ASK_SURE  150u
#define L_YES       151u
#define L_NO        152u
#define L_DETAILS   153u
#define L_WATCH     154u
#define L_BACK      155u
#define L_OFF       156u
#define L_SCREEN    157u                /* and on */
#define L_WITH      165u
#define L_GROSS_L   166u
#define L_SUMMARY   167u
#define L_BEST      168u
#define L_RECORD    169u
#define L_GROSS     170u
#define L_WITH_2    171u
#define L_DATE      173u
#define L_TIME      174u
#define L_RELEASE   175u
#define L_NOT_YET   176u
#define L_TAG_BOY   177u                /* and on, by the film */
#define L_TAG_GIRL  218u

/* PkwdBookWork */
#define BK_PARAM    0x0E4               /* PkwdBookParam: the player 0, the save 4 */
#define BK_STEP     0x254
#define BK_STATE    0x258
#define BK_AT       0x25C
#define BK_NEXT     0x264
#define BK_COUNT    0x278
#define BK_RESULT   0x288
#define BK_CAST_N   0x29C
#define BK_CAST     0x2A8               /* PkwdBookCastMember[6]: species, sex, level, item, Ability, two types, four moves, theirs */
#define BK_FILMS    0x410               /* u16: the film, its series from bit 8 on, bit 15 not filmed yet */
#define BK_ROLES    0x460               /* its role's name, a string buffer each */
#define CAST_SIZE   0x3C
#define BK_RUN      100u
#define BK_LIST     1u
#define BK_LEAVE    2u
#define BK_INPUT    100u

/* PkwdSelectscreenWork */
#define SC_PARAM    0x008               /* PkwdSelectscreenParam: the player 0, the result 8, the mode 0x10 */
#define SC_STATE    0x03C
#define SC_SORTED   0x268               /* PkwdSelectscreenMovie *[8], those with a film first */
#define SC_INPUT    3u
#define SC_FADE_OUT 13u
#define SC_NONE     8u
#define MV_SCREEN   0x00
#define MV_LOADED   0x04
#define MV_FILM     0x08
#define MV_GROSS    0x0C
#define MV_DATE     0x14
#define MV_TIME     0x18
#define MV_CAST     0x1C                /* u16 [6] */
#define MV_WATCHED  0x2C

/* PkwdRecordMonitorWork */
#define RC_PARAM    0x0C4               /* PkwdRecordMonitorParam: the player 0, the save 4 */
#define RC_STATE    0x1AC
#define RC_MODE     0x1B0
#define RC_LIST     0x1B4
#define RC_NEXT     0x1BC
#define RC_COUNT    0x1D0
#define RC_FILMS    0x1E8               /* PkwdRecordMonitorEntry, 4 bytes: the film, its series, flags */
#define RC_BEST     0x288               /* u8 by the film */
#define RC_RUN      100u
#define RC_MAIN     1u
#define RC_EXIT     2u
#define RC_INPUT    100u
#define FL_STARS    0x07u               /* how it ended: well, badly, strangely */
#define FL_NEW      0x08u
#define FL_NEW_BEST 0x10u
#define FL_SEEN     0x20u
/* PokestarRecord */
#define RD_GROSS    0x00
#define RD_CAST     0x04                /* u16 [6]: a species in ten bits, form, sex */

#define SE_MOVE   0x548
#define SE_DECIDE 0x54C
#define SE_BACK   0x551

extern void ov322_PKWD_BOOK_LoadCast(void *work, u32 film) WEAK;
extern u8 *POKESTAR_SAVE_GetRecord(void *save, u32 film) WEAK;
extern u32 MYSTATUS_GetSex(void *status) WEAK;
extern void UI_SetInputMode(int mode) WEAK;

const UiBattle *film_page_now(void);
void film_page_set(const UiBattle *m);

typedef struct Film {
    int film, series, fresh, screen;
    const u8 *movie;                    /* PkwdSelectscreenMovie */
    const u8 *record;                   /* PokestarRecord */
    int stars, best;
} Film;

static UiBattle g_m, g_was;
static Film g_film[FILMS];
static int g_n, g_cur, g_first, g_page, g_ask, g_ask_cur, g_turn, g_gone;
static u32 g_opened, g_seen, g_page_at, g_cur_at;
static char g_words[4096];
static size_t g_words_n;

static const char *keep(const char *s)
{
    const size_t n = strlen(s) + 1u;
    char *at = g_words + g_words_n;

    if (g_words_n + n > sizeof g_words) {
        return "";
    }
    memcpy(at, s, n);
    g_words_n += n;
    return at;
}

/* A line of the game's; with its breaks when `rows`. */
static const char *line(int bank, u32 index, int rows)
{
    const char *t = rows ? ui_game_text(2, OWN(bank), index) : ui_game_line(2, OWN(bank), index);

    return t != NULL ? keep(t) : "";
}

/* The same of a bank both games have, by Black's number. */
static const char *line_of(int bank, u32 index)
{
    const char *t = ui_game_line(2, bank, index);

    return t != NULL ? keep(t) : "";
}

/* In capitals, as the pages' titles are: the letters of the game's languages lie in Latin-1. */
static const char *capitals(const char *s)
{
    char t[64];
    int i, latin = 0;

    for (i = 0; s[i] != '\0' && i < (int)sizeof t - 1; i++) {
        const u8 b = (u8)s[i];

        t[i] = (b >= 'a' && b <= 'z') || (latin && b >= 0xA0u && b <= 0xBEu && b != 0xB7u) ? (char)(b - 32u) : s[i];
        latin = b == 0xC3u;
    }
    t[i] = '\0';
    return keep(t);
}

/* The breaks of the DS's narrow windows taken out. */
static const char *one_line(const char *s)
{
    char t[256], *q;

    snprintf(t, sizeof t, "%s", s);
    for (q = t; (q = strchr(q, '\n')) != NULL; ) {
        *q = ' ';
    }
    return keep(t);
}

static const char *filled(u32 index, const char *const *slot, int n)
{
    char t[256] = "";

    ui_game_text_fill(2, OWN(BANK_FILMS), index, slot, n, t, (int)sizeof t);
    return keep(t);
}

static u8 *book_work(void) { return (u8 *)ui_game_app(OV_BOOK); }
static u8 *screens_work(void) { return (u8 *)ui_game_app(OV_SCREENS); }
static u8 *records_work(void) { return (u8 *)ui_game_app(OV_RECORDS); }

/* ---- the posters: a/2/7/1, a picture of 16 colours each ---- */

#define POSTER_ARC "a/2/7/1"
#define POSTER_X 28                     /* what of the DS's upper screen it is */
#define POSTER_Y 16
#define POSTER_W 200
#define POSTER_H 108

static const UiImage *poster(int film)
{
    static const u8 k_poster[FILMS] = { 0, 11, 11, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 9, 9, 9, 9,
                                        10, 10, 10, 10, 12, 0 };
    static const u8 k_screen[13] = { 0x40, 0x41, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D };
    static u8 *px;
    static UiImage im = { POSTER_W, POSTER_H, NULL };
    static int shown = -1;
    static u32 gen;
    const int no = film >= 0 && film < FILMS ? k_poster[film] : 0;
    u32 cn = 0, sn = 0, pn = 0, size;
    u8 *chr, *scr, *pal;
    int x, y;

    if (shown == no && gen == eidos_ui_data_generation()) {
        return &im;
    }
    if (px == NULL) {
        im.rgba = px = (u8 *)malloc((size_t)POSTER_W * POSTER_H * 4u);
        if (px == NULL) {
            return NULL;
        }
    }
    chr = ui_path_member(POSTER_ARC, 0x32u + (u32)no, &cn);
    scr = ui_path_member(POSTER_ARC, k_screen[no], &sn);
    pal = ui_path_member(POSTER_ARC, 0x24u + (u32)no, &pn);
    /* NCGR: its data's size at 0x28, the data at 0x30; NSCR: the entries at 0x24; NCLR: the colours at 0x28 */
    if (chr != NULL && scr != NULL && pal != NULL && cn > 0x30u && sn > 0x24u && pn >= 0x28u + 32u && memcmp(chr + 0x10, "RAHC", 4) == 0
        && memcmp(scr + 0x10, "NRCS", 4) == 0 && memcmp(pal + 0x10, "TTLP", 4) == 0) {
        size = cn - 0x30u;
        for (y = 0; y < POSTER_H; y++) {
            for (x = 0; x < POSTER_W; x++) {
                const int sx = x + POSTER_X, sy = y + POSTER_Y;
                const u32 at = 0x24u + 2u * (u32)(sy / 8 * (int)(rd16(scr, 0x18) / 8u) + sx / 8);
                const u32 e = at + 1u < sn ? rd16(scr, at) : 0u;
                const int tx = (e & 0x400u) ? 7 - sx % 8 : sx % 8, ty = (e & 0x800u) ? 7 - sy % 8 : sy % 8;
                const u32 dot = (e & 0x3FFu) * 32u + (u32)(ty * 4 + tx / 2);
                const u32 v = dot < size ? (tx & 1) ? chr[0x30u + dot] >> 4 : chr[0x30u + dot] & 15u : 0u, c = rd16(pal, 0x28u + 2u * v);
                u8 *d = px + ((size_t)y * POSTER_W + (size_t)x) * 4;

                d[0] = (u8)((c & 31u) * 255u / 31u);
                d[1] = (u8)((c >> 5 & 31u) * 255u / 31u);
                d[2] = (u8)((c >> 10 & 31u) * 255u / 31u);
                d[3] = v != 0u ? 255 : 0;
            }
        }
        shown = no;
        gen = eidos_ui_data_generation();
    }
    free(chr);
    free(scr);
    free(pal);
    return shown == no ? &im : NULL;
}

/* ---- what the game does, on its own thread ---- */

enum { DO_FILM, DO_CAST, DO_LEAVE, DO_SCREEN, DO_LOOK };
#define DO_ARG(what, v) ((void *)(uintptr_t)((u32)(what) << 24 | (u32)(v)))

static void set32(u8 *w, u32 at, u32 v) { memcpy(w + at, &v, sizeof v); }

static void films_run(void *arg)
{
    const u32 what = (u32)(uintptr_t)arg >> 24, v = (u32)(uintptr_t)arg & 0xFFFFFFu;
    u8 *book = book_work(), *screens = screens_work(), *records = records_work();

    if (records != NULL) {
        if (rd32(records, RC_STATE) != RC_RUN || rd32(records, RC_MODE) != RC_MAIN || rd32(records, RC_LIST) != RC_INPUT) {
            return;
        }
        if (what == DO_LOOK) {          /* (PKWD_RECORD_MONITOR_MarkRecordsSeen goes by it) */
            records[RC_FILMS + 4u * (v < 40u ? v : 0u) + 2u] |= FL_SEEN;
            return;
        }
        UI_SetInputMode(0);
        set32(records, RC_NEXT, 0xFFFFFFFFu);
        set32(records, RC_MODE, RC_EXIT);
    } else if (book != NULL) {
        if (rd32(book, BK_STEP) != BK_RUN || rd32(book, BK_STATE) != BK_LIST || rd32(book, BK_AT) != BK_INPUT) {
            return;
        }
        if (what == DO_CAST) {
            ov322_PKWD_BOOK_LoadCast(book, v);
            return;
        }
        if (what == DO_FILM) {          /* PKWD_BOOK_RunList, MENU_FILM */
            set32(book, BK_RESULT, v);
        }
        UI_SetInputMode(0);
        set32(book, BK_NEXT, 0xFFFFFFFFu);
        set32(book, BK_STATE, BK_LEAVE);
    } else if (screens != NULL) {
        u8 *param = (u8 *)rdp(screens, SC_PARAM);
        const u16 result = (u16)(what == DO_SCREEN ? v : SC_NONE);

        if (rd32(screens, SC_STATE) != SC_INPUT || param == NULL || rdp(param, 8) == NULL) {
            return;
        }
        UI_SetInputMode(0);             /* PKWD_SELECTSCREEN_WatchMenu, _YesNoMenu, _Input */
        memcpy(rdp(param, 8), &result, sizeof result);
        set32(screens, SC_STATE, SC_FADE_OUT);
    }
}

static void game(int what, int v)
{
    (void)eidos_ui_game_call(films_run, DO_ARG(what, v));
    g_gone = what != DO_CAST && what != DO_LOOK;
}

/* ---- the films ---- */

static void films_read(const u8 *book, const u8 *screens, const u8 *records)
{
    static const u8 k_series[FILMS] = { 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                        0, 0 };
    int i;

    g_n = 0;
    for (i = 0; book != NULL && i < ui_clamp((int)rd32(book, BK_COUNT), 0, 40); i++) {
        const u32 v = rd16(book, BK_FILMS + 2u * (u32)i);

        g_film[g_n++] = (Film){ ui_min((int)(v & 255u), FILMS - 1), 0, (int)(v >> 15), -1, NULL, NULL, 0, 0 };
    }
    for (i = 0; records != NULL && i < ui_clamp((int)rd32(records, RC_COUNT), 0, 40); i++) {
        const u8 *q = records + RC_FILMS + 4u * (u32)i;
        const int film = ui_min(q[0], 39);

        g_film[g_n++] = (Film){ film, 0, (q[2] & FL_NEW) != 0u && (q[2] & FL_SEEN) == 0u, -1, NULL, POKESTAR_SAVE_GetRecord(rdp(rdp(records, RC_PARAM), 4), (u32)film),
                                (int)(q[2] & FL_STARS), records[RC_BEST + film] == 1u };
    }
    for (i = 0; screens != NULL && i < 8; i++) {
        const u8 *q = rdp(screens, SC_SORTED + 4u * (u32)i);

        if (gptr_ok(q) && rd32(q, MV_LOADED) == 1u) {
            g_film[g_n++] = (Film){ ui_clamp((int)rd32(q, MV_FILM), 0, FILMS - 1), 0, rd32(q, MV_WATCHED) != 1u, (int)rd32(q, MV_SCREEN), q, NULL, 0, 0 };
        }
    }
    for (i = 0; i < g_n; i++) {
        g_film[i].series = k_series[g_film[i].film];
    }
}

static void part(UiBattle *m, const char *label, const char *text)
{
    if (m->n_part < UI_STORY_ROWS) {
        m->part[m->n_part].label = label;
        m->part[m->n_part].text = text;
        m->part[m->n_part].now = 0;
        m->n_part++;
    }
}

static const char *number(u32 v, const char *form)
{
    char t[16];

    snprintf(t, sizeof t, form, v);
    return keep(t);
}

static const char *released(const u8 *q)
{
    const u32 day = rd32(q, MV_DATE), hour = rd32(q, MV_TIME);
    const char *d[3] = { number(2000u + (day >> 24), "%u"), number(day >> 16 & 255u, "%02u"), number(day >> 8 & 255u, "%02u") };
    const char *h[2] = { number(hour >> 16 & 255u, "%02u"), number(hour >> 8 & 255u, "%02u") };
    char t[96];

    snprintf(t, sizeof t, "%s  %s", filled(L_DATE, d, 3), filled(L_TIME, h, 2));
    return keep(t);
}

/* The line under the title: its star's name in it. */
static const char *tagline(const Film *f, int girl)
{
    char name[48] = "";
    const char *slot[1] = { name };

    (void)ui_species_name((int)(f->movie != NULL ? rd16(f->movie, MV_CAST) : rd16(f->record, RD_CAST) & 0x3FFu), name, (int)sizeof name);
    return one_line(filled((girl ? L_TAG_GIRL : L_TAG_BOY) + (u32)f->film, slot, 1));
}

/* Who plays in it: six numbers from q on, a record's with a form and a sex over the species. */
static const char *names(const u8 *q)
{
    char t[320] = "", name[48];
    int i;

    for (i = 0; i < 6; i++) {
        const int species = (int)(rd16(q, 2u * (u32)i) & 0x3FFu);

        if (species != 0 && ui_species_name(species, name, (int)sizeof name) > 0) {
            snprintf(t + strlen(t), sizeof t - strlen(t), "%s%s", t[0] != '\0' ? ", " : "", name);
        }
    }
    return keep(t);
}

/* What it took in, from tenths of a billion. */
static const char *grossed(int all)
{
    const char *slot[5] = { "", "", number((u32)all, "%u"), number((u32)(all / 10), "%u"), number((u32)(abs(all) % 10), "%u") };

    return filled(L_GROSS, slot, 5);
}

/* What the DS's upper screen says of the film under the cursor. */
static void about(UiBattle *m, const Film *f, int girl)
{
    if (f->record != NULL) {
        part(m, tagline(f, girl), "");
        part(m, line(BANK_FILMS, f->best ? L_BEST : L_RECORD, 0), grossed(ui_clamp((int)rd32(f->record, RD_GROSS), -9998, 9999)));
        part(m, line(BANK_FILMS, L_WITH_2, 0), names(f->record + RD_CAST));
    } else if (f->movie == NULL) {
        part(m, line(BANK_FILMS, L_PLOT_L, 0), line(BANK_FILMS, L_PLOT + (u32)f->film, 0));
        part(m, line(BANK_FILMS, L_MISSION_L, 0), line(BANK_FILMS, L_MISSION + (u32)f->film, 0));
    } else {
        part(m, tagline(f, girl), "");
        part(m, line(BANK_FILMS, L_RELEASE, 0), released(f->movie));
    }
}

/* ---- the details ---- */

static void details_film(UiBattle *m, const Film *f)
{
    const u8 *q = f->movie;

    part(m, line(BANK_FILMS, L_WITH, 0), names(q + MV_CAST));
    part(m, line(BANK_FILMS, L_GROSS_L, 0), rd32(q, MV_WATCHED) != 0u ? grossed((int)rd32(q, MV_GROSS)) : line(BANK_FILMS, L_NOT_YET, 0));
    part(m, line(BANK_FILMS, L_SUMMARY, 0), line(BANK_FILMS, L_PLOT + (u32)f->film, 0));
}

static void details_book(UiBattle *m, const Film *f, const u8 *w, int girl)
{
    const u8 *q = w + BK_CAST + CAST_SIZE * (u32)ui_clamp(g_turn - 1, 0, 5);
    UiPageMon *p = &m->mon[0];
    char t[96];
    int i;

    m->page = g_turn;
    m->pages = 1 + ui_clamp((int)rd32(w, BK_CAST_N), 0, 6);
    m->title = line(BANK_FILMS, L_CAST, 0);
    if (g_turn == 0) {
        char role[64] = "";

        (void)ui_strbuf_utf8(rdp(w, BK_ROLES + 4u * (u32)f->film), role, (int)sizeof role, 0);
        snprintf(t, sizeof t, "%s\n%s", role, line(BANK_COSTAR, (girl ? 123u : 41u) + (u32)f->film, 0));
        part(m, line(BANK_FILMS, L_ROLE, 0), keep(t));
        return;
    }
    m->story = UI_STORY_CAST;
    (void)ui_species_name((int)rd32(q, 0), t, (int)sizeof t);
    p->name = keep(t);
    p->species = (int)rd32(q, 0);
    p->gender = (int)rd32(q, 4);
    p->level = (int)rd32(q, 8);
    p->status = UI_NO_VALUE;
    m->type[0] = kit_type((int)rd32(q, 0x14));
    m->type[1] = rd32(q, 0x18) != rd32(q, 0x14) ? kit_type((int)rd32(q, 0x18)) : UI_NO_VALUE;
    part(m, line(BANK_FILMS, L_ABILITY_L, 0), rd32(q, 0x10) != 0u ? line_of(MSG_ABILITY, rd32(q, 0x10)) : "");
    part(m, line(BANK_FILMS, L_ITEM_L, 0), line_of(MSG_ITEM, rd32(q, 0x0C)));
    for (i = 0; i < 4; i++) {
        const int move = (int)rd32(q, 0x1Cu + 4u * (u32)i);

        m->cast[i].words = move != 0 && bt_move_name(move, t, (int)sizeof t) ? keep(t) : "";
        m->cast[i].right = "";
        m->cast[i].type = move != 0 ? kit_type((int)rd32(q, 0x2Cu + 4u * (u32)i)) : UI_NO_VALUE;
        m->cast[i].empty = move == 0;
    }
}

/* ---- the choice of what to do with one ---- */

enum { ASK_NONE, ASK_WHAT, ASK_SURE };

static void ask_open(int ask, const EidosUiFrame *in)
{
    g_ask = ask;
    g_ask_cur = 0;
    g_cur_at = in->frame;
}

static int is_removing(const u8 *screens)
{
    const u8 *param = screens != NULL ? rdp(screens, SC_PARAM) : NULL;

    return gptr_ok(param) && rd32(param, 0x10) == 1u;
}

static void ask_fill(UiBattle *m, const u8 *screens)
{
    static const u16 k_say[4][4] = { { L_ASK_FILM, L_ASK_FILM + 1u, L_ASK_FILM + 2u, L_ASK_FILM + 3u }, { L_ASK_WATCH, L_WATCH, L_DETAILS, L_BACK },
                                     { L_ASK_OFF, L_OFF, L_DETAILS, L_BACK }, { L_ASK_SURE, L_YES, L_NO, 0 } };
    const u16 *say = k_say[g_ask == ASK_SURE ? 3 : screens == NULL ? 0 : is_removing(screens) ? 2 : 1];
    const char *slot[1] = { line(BANK_FILMS, L_NAME + (u32)g_film[g_cur].film, 0) };
    int i;

    m->question = filled(say[0], slot, 1);
    m->n_row = g_ask == ASK_SURE ? 2 : 3;
    for (i = 0; i < m->n_row; i++) {
        m->row[i].words = line(BANK_FILMS, say[1 + i], 0);
    }
    m->cur = g_ask_cur;
}

static void ask_choose(int at, const u8 *book, const u8 *screens, const EidosUiFrame *in)
{
    const Film *f = &g_film[g_cur];

    eidos_ui_sound(at == 2 || (g_ask == ASK_SURE && at == 1) ? SE_BACK : SE_DECIDE);
    if (g_ask == ASK_SURE) {
        g_ask = ASK_NONE;
        if (at == 0) {
            game(DO_SCREEN, f->screen);
        }
    } else if (at == 1) {
        g_page = UI_STORY_ABOUT;
        g_page_at = in->frame;
        g_turn = 0;
        g_ask = ASK_NONE;
        if (book != NULL) {
            game(DO_CAST, f->film);
        }
    } else if (at == 0 && is_removing(screens)) {
        ask_open(ASK_SURE, in);
    } else {
        g_ask = ASK_NONE;
        if (at == 0) {
            game(book != NULL ? DO_FILM : DO_SCREEN, book != NULL ? f->film : f->screen);
        }
    }
}

/* ---- the page ---- */

static int films_match(void)
{
    return UI_THEME_PAGE(battle) && (book_work() != NULL || screens_work() != NULL || (records_work() != NULL && POKESTAR_SAVE_GetRecord != NULL)) && ov322_PKWD_BOOK_LoadCast != NULL && UI_SetInputMode != NULL;
}

static void move_to(int to, const EidosUiFrame *in)
{
    if (to != g_cur && to >= 0 && to < g_n) {
        g_cur = to;
        g_cur_at = in->frame;
        eidos_ui_sound(SE_MOVE);
    }
}

static void list_input(u32 k, int just_look, const EidosUiFrame *in)
{
    const int turned = eidos_ui_wheel(ui_spot_box(&g_was.list_box)), was = g_cur;
    int i, dx, dy;

    if (ui_key_arrow(k, &dx, &dy)) {
        move_to(dy != 0 ? (g_cur + dy + g_n) % ui_max(1, g_n) : ui_clamp(g_cur + dx * ROWS, 0, g_n - 1), in);
    } else if (k & (BW_KEY_L | BW_KEY_R)) {
        move_to(ui_clamp(g_cur + (k & BW_KEY_R ? ROWS : -ROWS), 0, g_n - 1), in);
    }
    if (g_cur != was) {
        g_first = ui_clamp(g_first, g_cur - ROWS + 1, g_cur);
    }
    g_first = ui_clamp(g_first + turned, 0, ui_max(0, g_n - ROWS));
    for (i = 0; i < g_was.n_list; i++) {
        if (ui_spot_hit(&g_was.list[i].spot) & EIDOS_UI_CLICK) {
            const int at = g_was.list_first + i, same = at == g_cur;

            move_to(at, in);
            if (same && !just_look) {
                ask_open(ASK_WHAT, in);
                eidos_ui_sound(SE_DECIDE);
            }
            return;
        }
    }
    if ((k & BW_KEY_A) && g_n > 0 && !just_look) {
        ask_open(ASK_WHAT, in);
        eidos_ui_sound(SE_DECIDE);
    } else if ((k & BW_KEY_B) || eidos_ui_right_click()) {
        eidos_ui_sound(SE_BACK);
        game(DO_LEAVE, 0);
    }
}

static void ask_input(u32 k, const u8 *book, const u8 *screens, const EidosUiFrame *in)
{
    const int n = g_ask == ASK_SURE ? 2 : 3;
    int i, dx, dy;

    if (ui_key_arrow(k, &dx, &dy) && dy != 0) {
        g_ask_cur = (g_ask_cur + dy + n) % n;
        g_cur_at = in->frame;
        eidos_ui_sound(SE_MOVE);
    }
    for (i = 0; i < n && i < g_was.n_row; i++) {
        const int st = ui_spot_hit(&g_was.row[i].spot);

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() && i != g_ask_cur) {
            g_ask_cur = i;
            g_cur_at = in->frame;
        }
        if (st & EIDOS_UI_CLICK) {
            ask_choose(i, book, screens, in);
            return;
        }
    }
    if (k & BW_KEY_A) {
        ask_choose(g_ask_cur, book, screens, in);
    } else if ((k & BW_KEY_B) || eidos_ui_right_click()) {
        ask_choose(n - 1, book, screens, in);
    }
}

static void details_input(u32 k, const u8 *book, const EidosUiFrame *in)
{
    const int pages = book != NULL ? 1 + ui_clamp((int)rd32(book, BK_CAST_N), 0, 6) : 1;
    int dx = 0, dy = 0;

    (void)ui_key_arrow(k, &dx, &dy);
    if (ui_spot_hit(&g_was.prev) & EIDOS_UI_CLICK) {
        dx = -1;
    } else if (ui_spot_hit(&g_was.next) & EIDOS_UI_CLICK) {
        dx = 1;
    }
    if (dx != 0 && pages > 1) {         /* (round, as the DS turns them) */
        g_turn = (g_turn + dx + pages) % pages;
        g_page_at = in->frame;
        eidos_ui_sound(SE_MOVE);
    } else if ((k & (BW_KEY_A | BW_KEY_B)) || eidos_ui_right_click()) {
        g_page = UI_STORY_LIST;
        g_page_at = in->frame;
        eidos_ui_sound(SE_BACK);
    }
}

static void films_run_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const u32 k_rgb[4] = { 0xF08048u, 0x38C868u, 0xF08098u, 0xA878C8u };         /* the game's, by the series */
    static char clock[8];
    static int seen = -1;
    const u8 *book = book_work(), *screens = book != NULL ? NULL : screens_work(), *records = book == NULL && screens == NULL ? records_work() : NULL;
    const u8 *param;
    UiBattle *m = &g_m;
    UiPageTop top;
    int live, girl, i, tapped;
    u32 k = 0;

    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    view->hold_world = 1;
    eidos_ui_no_hold();
    if (in->frame - g_seen > 2u) {
        g_opened = g_page_at = g_cur_at = in->frame;
        g_page = UI_STORY_LIST;
        g_cur = g_first = g_ask = g_turn = g_gone = 0;
        seen = -1;
        memset(&g_m, 0, sizeof g_m);
    }
    g_seen = in->frame;
    g_was = g_m;
    memset(m, 0, sizeof *m);
    g_words_n = 0;
    if (records != NULL && !gptr_ok(rdp(records, RC_PARAM))) {
        records = NULL;
    }
    films_read(book, screens, records);
    g_cur = ui_clamp(g_cur, 0, ui_max(0, g_n - 1));
    live = !g_gone && (book != NULL ? rd32(book, BK_STEP) == BK_RUN && rd32(book, BK_STATE) == BK_LIST && rd32(book, BK_AT) == BK_INPUT
                     : screens != NULL ? rd32(screens, SC_STATE) == SC_INPUT
                     : records != NULL && rd32(records, RC_STATE) == RC_RUN && rd32(records, RC_MODE) == RC_MAIN && rd32(records, RC_LIST) == RC_INPUT);
    param = book != NULL ? rdp(book, BK_PARAM) : screens != NULL ? rdp(screens, SC_PARAM) : records != NULL ? rdp(records, RC_PARAM) : NULL;
    girl = gptr_ok(param) && MYSTATUS_GetSex != NULL && gptr_ok(rdp(param, 0)) && MYSTATUS_GetSex(rdp(param, 0)) == 1u;
    eidos_ui_take_keys(BW_KEY_GAME);
    if (live) {
        k = eidos_ui_keys_pressed();
        tapped = ui_page_hints_tapped(&g_was.hints);
        if (tapped >= 0) {              /* A, B */
            k |= g_page == UI_STORY_LIST && tapped == 0 && g_was.hints.n > 1 ? BW_KEY_A : BW_KEY_B;
        }
        if (g_page != UI_STORY_LIST) {
            details_input(k, book, in);
        } else if (g_ask != ASK_NONE) {
            ask_input(k, book, screens, in);
        } else {
            list_input(k, records != NULL, in);
        }
    }

    if (live && records != NULL && g_cur < g_n && seen != g_cur) {
        seen = g_cur;
        game(DO_LOOK, g_cur);
    }

    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_page_at;
    m->in.closing = UI_NEVER;
    m->state = m->state_before = UI_BTL_STORY;
    m->story = g_page;
    m->press_age = UI_NEVER;
    m->cur_age = in->frame - g_cur_at;
    m->cur = -1;
    m->title = m->film = m->held = m->refusal = m->mon_ability = m->mon_ability_text = m->last_label = m->say.words = "";
    m->last.words = m->last.right = "";
    m->hints.right = "";
    m->mon[0].status = UI_NO_VALUE;
    m->mon[0].gender = 2;
    m->part_title = line(BANK_FILMS, L_TITLE, 0);
    for (i = 0; i < UI_BATTLE_ROWS; i++) {
        m->row[i].words = m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].rgb = PURPLE;
    }
    if (g_n > 0) {
        const Film *f = &g_film[g_cur];

        m->film = line(BANK_FILMS, L_NAME + (u32)f->film, 0);
        m->poster = poster(f->film);
        for (i = 0; i < 3; i++) {       /* the marks of its ends, as they lie on the DS's screen */
            static const UiSheet sheet = { "a/1/0/0", 21, 2, 27, 39 };

            m->star[i] = (f->stars >> i & 1) != 0 ? ui_cell_picture(&sheet, 10 + i, 0, 4096, NULL, NULL) : NULL;
        }
        if (g_page == UI_STORY_LIST) {
            about(m, f, girl);
        } else if (book != NULL) {
            details_book(m, f, book, girl);
        } else {
            details_film(m, f);
        }
    }
    if (g_page == UI_STORY_LIST) {
        m->title = capitals(book != NULL ? line(BANK_FILMS, L_SCRIPT, 0) : line(BANK_PLACES, PLACE_STUDIOS, 0));
        m->list_first = g_first;
        m->list_all = g_n;
        m->list_cur = g_cur;
        m->n_list = ui_clamp(g_n - g_first, 0, ROWS);
        for (i = 0; i < m->n_list; i++) {
            const Film *f = &g_film[g_first + i];

            m->list[i].words = line(BANK_FILMS, L_NAME + (u32)f->film, 0);
            m->list[i].right = f->screen >= 0 ? line(BANK_FILMS, L_SCREEN + (u32)f->screen, 0) : "";
            m->list[i].fresh = f->fresh;
            m->list[i].rgb = k_rgb[f->series & 3];
            m->list[i].type = UI_NO_VALUE;
        }
        if (g_ask != ASK_NONE && g_n > 0) {
            ask_fill(m, screens);
        }
    } else if (m->title[0] == '\0') {
        m->title = capitals(line(BANK_FILMS, L_DETAILS, 0));
    }
    ui_page_top(&top, m->title, "", clock, (int)sizeof clock);
    m->clock = top.clock;
    m->clock_colon = top.colon;
    if (g_page == UI_STORY_LIST && records == NULL && g_n > 0) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
    }
    ui_page_hint(&m->hints, "B", ui_tr("Back"));
    film_page_set(m);
    ui_page_own_motion();
    ui_theme_pages()->battle(c, m);
}

static const EidosUiRecipe films_recipe = { "film-list", films_match, films_run_page, NULL, 0 };

const EidosUiRecipe *const ui_recipes_films[] = { &films_recipe };
const u32 ui_recipes_films_count = 1;
