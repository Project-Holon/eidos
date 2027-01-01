/*
 * engine/ui/recipe_words.c -- the easy chat (overlay 110, PMS_INPUT) as a
 * theme's page (pages/words.h).  Kosmos, which has no pages, draws it in
 * pages/bw_words.c; another theme without the page leaves it to the DS's screens.
 *
 * The keys are the game's own.  A click or a tap goes to the place the thing
 * has on the lower screen, so the game does what it does for the stylus.  The
 * game keeps for itself whether keys or the stylus are in use, and the first
 * key after a tap only changes that: here that key counts.
 *
 * The structs are read by offset (src/game/ov110/pms_input_types.h,
 * pms_input_data.c), the same in Black 2 and White 2.
 */

#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "choice_list.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "input.h"
#include "kit.h"
#include "overlay.h"
#include "overlay_image.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui.h"
#include "ui_lang.h"

#define WEAK __attribute__((weak))

#define OV_WORDS 110

struct Proc;
struct PmsInput;
struct PmsInputView;
struct PmsiSearch;
struct PmsSelectGraphic;

extern int  ov110_PMS_INPUT_ProcMain(struct Proc *proc, int unused, int args, struct PmsInput *input) WEAK;
extern int  ov110_PMS_SELECT_GRAPHIC_ProcMain(void *unused, int *state, void *unused2, struct PmsSelectGraphic *p) WEAK;
extern int  ov110_PMS_INPUT_HandleMenu(struct PmsInput *input, unsigned int *state) WEAK;
extern int  ov110_PMS_INPUT_HandleBrowse(struct PmsInput *input, unsigned int *state) WEAK;
extern int  ov110_PMS_INPUT_HandleWordList(struct PmsInput *input, unsigned int *state) WEAK;
extern void ov110_PMS_INPUT_VIEW_SetEditText(struct PmsInputView *view, const void *rect, u8 n) WEAK;
extern int  ov110_PMSI_SEARCH_GetKeyCount(void) WEAK;
extern u16  ov110_PMSI_SEARCH_GetKeyChar(u32 i) WEAK;
extern void ov110_PMSI_SEARCH_GetKeyPosition(u32 i, int *column, int *row) WEAK;
extern u16  ov110_PMSI_SEARCH_GetResultWordId(struct PmsiSearch *s, u32 resultIndex) WEAK;
extern u8   ov110_PMSI_SEARCH_GetInputCount(struct PmsiSearch *s) WEAK;
extern u8   ov110_PMSI_SEARCH_HasResults(struct PmsiSearch *s) WEAK;
extern int  PMS_WORD_SplitWordId(u32 v, u32 *bankIndex, u32 *wordIndex) WEAK;
extern int  PMSI_PARAM_HasInitialSentence(const void *param) WEAK;
extern void *PMS_WORD_GetSaveEntry(char *save, int i) WEAK;

/* PmsSelectGraphic, the messages registered */
#define SL_SAVE      0x20u
#define SL_MENU      0x68u
#define SL_CHOSEN    0x95u          /* 255: none */
#define SL_TOP       0x96u          /* of the three rows in view on the DS */
#define SL_FILLED    0x97u
#define SL_ROW_N      0x98u          /* one more than filled: ADD NEW MESSAGES */
#define SL_LIST      0xACu
enum { KEPT_LIST = 4, KEPT_MENU = 9, KEPT_LAST = 12 };      /* its states; the later ones open the input and come back */
/* PmsInput */
#define PI_PARAM     0x00u
#define PI_MODE      0x04u          /* 0 one word, 1 two, 2 a sentence */
#define PI_SENTENCE  0x08u          /* PmsData: kind, number, two words */
#define PI_WORDS     0x10u
#define PI_VIEW      0x14u
#define PI_DATA      0x18u
#define PI_SEARCH    0x1Cu
#define PI_STATE     0x20u
#define PI_HANDLER   0x24u
#define PI_SUB       0x30u
#define PI_CANCEL    0x48u
#define PI_SLOT      0x4Au
#define PI_CURSOR    0x4Cu
#define PI_ROW       0x54u          /* the word list's first row in view */
#define PI_CELLS     0x58u
#define PI_X         0x5Au
#define PI_Y         0x5Bu
#define PI_BACK      0x60u
#define PI_SLOTS     0x68u
#define PI_BROWSE    0x69u          /* 1: by letters */
#define PI_STYLUS    0x70u
/* PmsInputData */
#define PD_COUNTS    0x08u
#define PD_STARTS    0x38u
#define PD_WORDS     0x68u
/* PmsiSearch: the letters typed, by the keys' numbers */
#define PS_KEYS      0xAD4u         /* u16[13] */
#define PS_COUNT     0xAF0u
#define AT_LIST      252
#define AT_ERASE     253
#define AT_BACK      254
#define NO_WORD      0xFFFFu
#define PICTURE_BIT  0x800u         /* a word that is a moving picture; its number from 1 below */

#define BANK_HELP    146            /* 14 CONFIRM, 15 QUIT, 22 to 27 what to do */
#define BANK_GROUPS  145            /* the groups' names; 13 "???" */

/* the lower screen */
#define FOOT_Y       180
#define CONFIRM_Y    156
#define BUTTON_X     219
#define SWITCH_X     20
#define BACK_X       244
#define SHOW_X       76             /* under the letters */
#define ERASE_X      148
#define PREV_X       9
#define NEXT_X       245
#define TURN_Y       23
#define KEY_X        5              /* a letter's key: its place in the game's table */
#define KEY_STEP     24
#define TAP_FRAMES   3

static const UiSheet k_pictures = { "a/0/4/3", 44, 1, 32, 38 };

const UiWordsPage *words_page_now(void);
void kosmos_words(EidosUiCtx *c, UiWordsPage *m) WEAK;     /* pages/bw_words.c */

/* The style's drawing of the page, or NULL. */
static void (*drawing(void))(EidosUiCtx *, UiWordsPage *)
{
    const UiThemeOps *t = ui_theme_active();

    if (t != NULL && t->pages == NULL) {
        return kosmos_words;
    }
    return UI_THEME_PAGE(words) ? ui_theme_pages()->words : NULL;
}

static UiWordsPage g_m;
static u32 g_kept_state;            /* the step of the list's program */
static u32 g_seen, g_opened, g_step_at, g_cur_at, g_tapped;
static char g_text[4][96];          /* the sentence's own words */
static char g_word[2][64], g_item[UI_WORDS_LIST][64], g_kept[UI_WORDS_ROWS][160], g_answer[3][32], g_key[UI_WORDS_KEYS][8], g_group[UI_WORDS_GROUPS][48];

static int runs(const void *proc, const void *fn)
{
    const void *data = proc != NULL ? rdp(proc, PROC_DATA) : NULL;
    const u32 word = data != NULL ? rd32(data, 4) : 0u;

    return fn != NULL && word != 0u && ((uintptr_t)word == (uintptr_t)fn || (const void *)bw_ovl_code_entry(word) == fn);
}

/* The easy chat's work: of the list of the messages registered (PMS_SELECT_GRAPHIC), which the Trainer Card and the
 * Union Room open, or (`*input`) of the program that writes one: it runs inside that list's program, or a letter's. */
static u8 *words_work(int *input)
{
    /* whose program list, and where it is in their work */
    static const u16 k_host[][2] = { { 111, 0x08 }, { 136, 0x1C } };
    const void *proc;
    u8 *kept = NULL;
    int depth;
    u32 i;

    *input = 0;
    if (!bw_overlay_is_loaded(OV_WORDS)) {
        return NULL;
    }
    for (proc = ui_game_proc(), depth = 0; proc != NULL && depth < 4 && rd32(proc, PROC_SEQ) == PROC_SEQ_MAIN; depth++) {
        const void *w = rdp(proc, PROC_WORK), *sys = NULL;

        if (w == NULL) {
            break;
        }
        if (runs(proc, (const void *)ov110_PMS_INPUT_ProcMain)) {
            *input = 1;
            return (u8 *)w;
        }
        if (runs(proc, (const void *)ov110_PMS_SELECT_GRAPHIC_ProcMain)) {
            kept = (u8 *)w;
            g_kept_state = rd32(proc, PROC_SUBSEQ);
            sys = rdp(w, SL_LIST);
        }
        for (i = 0; sys == NULL && i < sizeof k_host / sizeof k_host[0]; i++) {
            if (rds32(proc, PROC_OVERLAY) == k_host[i][0]) {
                sys = rdp(w, k_host[i][1]);
            }
        }
        proc = sys != NULL ? ui_procsys_top(sys) : NULL;
    }
    return kept;
}

static int words_match(void)
{
    int input;

    return words_work(&input) != NULL && drawing() != NULL;
}

const UiWordsPage *words_page_now(void)
{
    int input;

    return g_seen != 0u && words_work(&input) != NULL && input ? &g_m : NULL;
}

/* A word by its number, into `out`; a picture word has a picture and no text. */
static const UiImage *word_of(u32 id, char *out, int cap)
{
    static const u16 k_words[13] = { 284, 286, 287, 285, 149, 150, 151, 152, 153, 154, 155, 148, 156 };     /* g_pmsWordBankFileIds */
    u32 bank = 0, line = 0;
    int ox, oy;

    out[0] = '\0';
    if (id == NO_WORD) {
        return NULL;
    }
    if (id & PICTURE_BIT) {
        const int n = (int)(id & (PICTURE_BIT - 1u)) - 1;

        return n >= 0 ? ui_cell_picture(&k_pictures, n, ui_cell_frame(&k_pictures, n, g_seen), 4096, &ox, &oy) : NULL;
    }
    if (PMS_WORD_SplitWordId != NULL && PMS_WORD_SplitWordId(id, &bank, &line) && bank < 13u) {
        (void)ui_bank_text(2, k_words[bank], line, out, cap, 0, NULL);
    }
    return NULL;
}

/* The number of a word in the list that is open. */
static u32 list_word(const u8 *w, int i)
{
    const u8 *data = (const u8 *)rdp(w, PI_DATA);
    void *search = rdp(w, PI_SEARCH);

    if (rd8(w, PI_BROWSE) == 0u) {
        const u32 group = rd16(w, PI_CURSOR);

        return data != NULL && group < UI_WORDS_GROUPS ? rd16(data, PD_WORDS + 2u * (rd32(data, PD_STARTS + 4u * group) + (u32)i)) : NO_WORD;
    }
    return search != NULL && ov110_PMSI_SEARCH_GetResultWordId != NULL ? ov110_PMSI_SEARCH_GetResultWordId((struct PmsiSearch *)search, (u32)i) : NO_WORD;
}

static void piece_put(int place, int line, const char *text)
{
    UiWordsPiece *p;

    if (g_m.n_piece >= UI_WORDS_PIECES || (place < 0 && text[0] == '\0')) {
        return;
    }
    p = &g_m.piece[g_m.n_piece++];
    memset(p, 0, sizeof *p);
    p->text = text;
    p->place = place;
    p->line = line;
}

/* What is written: the game's sentence with its places (`fixed`: the words are part of it), or the places alone. */
static void pieces_of(const u8 *sentence, const u8 *word, u32 mode, int fixed)
{
    static const u16 k_bank[UI_WORDS_TYPES] = { 94, 96, 99, 93, 98 };     /* Table_0209F724: the sentences by their kind */
    static const char *const k_mark[2] = { "\001", "\002" };
    const UiImage *picture[2];
    const u32 kind = sentence != NULL ? rd16(sentence, 0) : UI_WORDS_TYPES;
    char all[256], *at, *from;
    int i, n = 0, line = 0;

    for (i = 0; i < 2; i++) {
        picture[i] = word_of(rd16(word, 2u * (u32)i), g_word[i], (int)sizeof g_word[i]);
    }
    g_m.n_piece = 0;
    if (mode < 2u) {
        for (i = 0; i <= (int)mode; i++) {
            piece_put(i, i, g_word[i]);
        }
    } else if (kind < UI_WORDS_TYPES) {
        UiTextTags tags = { k_mark, 2, NULL, NULL, NULL, NULL };

        if (ui_bank_text(2, k_bank[kind], rd16(sentence, 2), all, (int)sizeof all, UI_TEXT_LINES, &tags) > 0) {
            for (from = at = all;; at++) {
                const char c = *at;

                if (c != '\0' && c != '\n' && c != '\001' && c != '\002') {
                    continue;
                }
                *at = '\0';
                if (n < 4) {
                    snprintf(g_text[n], sizeof g_text[n], "%.95s", from);
                    piece_put(-1, line, g_text[n]);
                    n += g_text[n][0] != '\0';
                }
                if (c == '\0') {
                    break;
                }
                if (c == '\n') {
                    line++;
                } else {
                    piece_put(c - 1, line, g_word[c - 1]);
                }
                from = at + 1;
            }
        }
    }
    for (i = 0; i < g_m.n_piece; i++) {
        if (g_m.piece[i].place >= 0) {
            g_m.piece[i].picture = picture[g_m.piece[i].place];
            g_m.piece[i].place = fixed ? -1 : g_m.piece[i].place;
        }
    }
}

static void pieces_read(const u8 *w)
{
    const u32 mode = rd32(w, PI_MODE);

    pieces_of(w + PI_SENTENCE, w + (mode == 2u ? PI_SENTENCE + 4u : PI_WORDS), mode, 0);
}

static int finished(void)
{
    int i;

    for (i = 0; i < g_m.n_piece; i++) {
        if (g_m.piece[i].place >= 0 && g_m.piece[i].text[0] == '\0' && g_m.piece[i].picture == NULL) {
            return 0;
        }
    }
    return 1;
}

static void groups_read(const u8 *w)
{
    /* sPmsivCategoryLabelIds: which name of the bank stands in which cell */
    static const u8 k_name[UI_WORDS_GROUPS] = { 0, 1, 2, 3, 11, 5, 12, 6, 7, 8, 10, 9 };
    const u8 *data = (const u8 *)rdp(w, PI_DATA);
    int i;

    for (i = 0; i < UI_WORDS_GROUPS; i++) {
        g_m.group[i].on = data != NULL && rd32(data, PD_COUNTS + 4u * (u32)i) != 0u;
        snprintf(g_group[i], sizeof g_group[i], "%s", ui_game_line(2, BANK_GROUPS, g_m.group[i].on ? k_name[i] : 13u));
        g_m.group[i].label = g_group[i];
    }
}

static void letters_read(const u8 *w)
{
    static char typed[64], found[48];
    struct PmsiSearch *s = (struct PmsiSearch *)rdp(w, PI_SEARCH);
    const int n = ov110_PMSI_SEARCH_GetKeyCount != NULL ? ov110_PMSI_SEARCH_GetKeyCount() : 0;
    int i, x, y, results = s != NULL && ov110_PMSI_SEARCH_HasResults != NULL ? (int)ov110_PMSI_SEARCH_HasResults(s) : 0;

    g_m.n_key = ui_clamp(n, 0, UI_WORDS_KEYS);
    g_m.columns = 0;
    for (i = 0; i < g_m.n_key; i++) {
        const u16 c = ov110_PMSI_SEARCH_GetKeyChar((u32)i);

        (void)ui_utf8(&c, 1, g_key[i], (int)sizeof g_key[i], 0);
        ov110_PMSI_SEARCH_GetKeyPosition((u32)i, &x, &y);
        g_m.key[i].label = g_key[i];
        g_m.key[i].x = (x - KEY_X) / KEY_STEP;
        g_m.key[i].y = y / KEY_STEP - 1;
        g_m.columns = ui_max(g_m.columns, g_m.key[i].x + 1);
    }
    typed[0] = '\0';
    if (s != NULL && ov110_PMSI_SEARCH_GetInputCount != NULL) {
        const int count = (int)ov110_PMSI_SEARCH_GetInputCount(s);
        int at = 0;

        for (i = 0; i < count && at < (int)sizeof typed - 8; i++) {
            const u32 k = rd16(s, PS_KEYS + 2u * (u32)i);

            if (k < (u32)g_m.n_key) {
                at += snprintf(typed + at, sizeof typed - (size_t)at, "%s", g_key[k]);
            }
        }
    }
    snprintf(found, sizeof found, ui_trf("%d words found"), results);
    g_m.typed = typed;
    g_m.found = found;
    g_m.show.on = results > 0;
    g_m.erase.on = typed[0] != '\0';
}

static void list_read(const u8 *w)
{
    int i;

    g_m.total = ui_max(0, (int)rd16(w, PI_CELLS) - 2);          /* (two empty cells stand under the last word) */
    g_m.first = ui_clamp(2 * (int)rd16(w, PI_ROW), 0, g_m.total);
    g_m.n = ui_min(g_m.total - g_m.first, UI_WORDS_LIST);
    for (i = 0; i < g_m.n; i++) {
        g_m.item[i].picture = word_of(list_word(w, g_m.first + i), g_item[i], (int)sizeof g_item[i]);
        g_m.item[i].label = g_item[i];
    }
}

/* What the page shows now, or 0: it opens, closes or turns, and stays as it was. */
static int step_read(const u8 *w)
{
    const void *h = rdp(w, PI_HANDLER);
    const u32 state = rd32(w, PI_STATE), mode = rd32(w, PI_MODE);
    int step, cur = -1;

    pieces_read(w);
    g_m.button = -1;
    g_m.side = -1;
    g_m.place = -1;
    if (h == (const void *)ov110_PMS_INPUT_HandleMenu) {
        const u32 buttons = mode == 2u ? 2u : 1u;

        step = UI_WORDS_LINE;
        if (state == buttons || rdp(w, PI_SUB) != NULL) {
            g_m.button = rd16(w, PI_CANCEL) != 0u;
        } else {
            g_m.place = (int)rd16(w, PI_SLOT);
        }
    } else if (h == (const void *)ov110_PMS_INPUT_HandleBrowse) {
        const int at = (int)rd16(w, PI_CURSOR);

        g_m.place = (int)rd16(w, PI_SLOT);
        step = rd8(w, PI_BROWSE) != 0u ? UI_WORDS_LETTER : UI_WORDS_GROUP;
        g_m.side = at >= AT_LIST && at <= AT_BACK ? at - AT_LIST : -1;
        cur = g_m.side < 0 ? at : -1;
    } else if (h == (const void *)ov110_PMS_INPUT_HandleWordList) {
        g_m.place = (int)rd16(w, PI_SLOT);
        step = UI_WORDS_CHOOSE;
        list_read(w);
        cur = rd16(w, PI_BACK) != 0u ? -1 : 2 * (int)rd8(w, PI_Y) + (int)rd8(w, PI_X);
        cur = cur < g_m.n ? cur : -1;
    } else {
        return 0;
    }
    if (step == UI_WORDS_GROUP) {
        groups_read(w);
    } else if (step == UI_WORDS_LETTER) {
        letters_read(w);
    }
    if (step != g_m.step) {
        g_m.step = step;
        g_step_at = g_cur_at = g_seen;
    }
    if (cur != g_m.cur) {
        g_m.cur = cur;
        g_cur_at = g_seen;
    }
    return 1;
}

static const char *help_line(const u8 *w)
{
    const int step = g_m.step;
    const u32 line = step == UI_WORDS_LINE ? (rd32(w, PI_MODE) == 2u ? 22u : 23u) : step == UI_WORDS_GROUP ? 27u : step == UI_WORDS_LETTER ? 25u
                     : rd8(w, PI_BROWSE) != 0u ? 26u : 24u;

    return ui_game_text(2, BANK_HELP, line);
}

/* A message registered, on one line; a picture word stands as three dots. */
static void kept_line(const u8 *sentence, char *out, int cap)
{
    int i, n = 0;

    pieces_of(sentence, sentence + 4, 2u, 1);
    out[0] = '\0';
    for (i = 0; i < g_m.n_piece && n < cap - 1; i++) {
        const UiWordsPiece *q = &g_m.piece[i];

        n += snprintf(out + n, (size_t)(cap - n), "%s%s", i > 0 && q->line != g_m.piece[i - 1].line ? " " : "", q->picture != NULL ? "\xE2\x80\xA6" : q->text);
    }
}

/* The messages registered; 0: the program opens the input or comes back from it. */
static int kept_read(const u8 *w, u32 state)
{
    static const u8 k_answer[3] = { 13, 16, 20 };           /* gPmsSelectGraphicMenuTextIds: USE, EDIT, QUIT */
    const u32 chosen = rd8(w, SL_CHOSEN);
    const int filled = (int)rd8(w, SL_FILLED), cur = chosen < rd8(w, SL_ROW_N) ? (int)chosen : -1;
    char *save = (char *)rdp(w, SL_SAVE);
    const void *menu = state == KEPT_MENU ? rdp(w, SL_MENU) : NULL;
    int i;

    if (state == 0u || state > KEPT_LAST || save == NULL || PMS_WORD_GetSaveEntry == NULL) {
        return 0;
    }
    if (g_m.step != UI_WORDS_KEPT) {
        g_m.step = UI_WORDS_KEPT;
        g_m.first = 0;
        g_step_at = g_cur_at = g_seen;
    }
    g_m.total = (int)rd8(w, SL_ROW_N);
    g_m.first = cur >= 0 ? ui_clamp(g_m.first, cur - UI_WORDS_ROWS + 1, cur) : g_m.first;
    g_m.first = ui_clamp(g_m.first, 0, ui_max(0, g_m.total - UI_WORDS_ROWS));
    g_m.n = ui_min(g_m.total - g_m.first, UI_WORDS_ROWS);
    for (i = 0; i < g_m.n; i++) {
        const int at = g_m.first + i;

        if (at < filled) {
            kept_line((const u8 *)PMS_WORD_GetSaveEntry(save, at), g_kept[i], (int)sizeof g_kept[i]);
        } else {
            snprintf(g_kept[i], sizeof g_kept[i], "%s", ui_game_line(2, BANK_HELP, 17));
        }
        g_m.item[i].label = g_kept[i];
        g_m.item[i].picture = NULL;
    }
    g_m.n_piece = 0;
    if (cur >= 0 && cur < filled) {
        const u8 *sentence = (const u8 *)PMS_WORD_GetSaveEntry(save, cur);

        pieces_of(sentence, sentence + 4, 2u, 1);
    }
    g_m.place = g_m.button = g_m.side = -1;
    g_m.n_type = 0;
    if (cur - g_m.first != g_m.cur) {
        g_m.cur = cur >= 0 ? cur - g_m.first : -1;
        g_cur_at = g_seen;
    }
    g_m.n_answer = menu != NULL ? ui_min(ui_taskmenu_count(menu), 3) : 0;
    g_m.answer_cur = menu != NULL ? (int)rd8(menu, 0) : 0;
    for (i = 0; i < 3; i++) {
        snprintf(g_answer[i], sizeof g_answer[i], "%s", ui_game_line(2, BANK_HELP, k_answer[i]));
        g_m.answer[i].label = g_answer[i];
        g_m.answer[i].on = 1;
    }
    g_m.prompt = ui_game_text(2, BANK_HELP, 21);
    return 1;
}

static int clicked(const UiSpot *s)
{
    return (ui_spot_hit(s) & EIDOS_UI_CLICK) != 0;
}

static int tap_at(int x, int y)
{
    eidos_ui_tap(x, y, TAP_FRAMES);
    g_tapped = g_seen;
    return 1;
}

/* A key as if no stylus had been there. */
static void key_now(u8 *w, u32 key)
{
    const u32 keys = 0u;

    memcpy(w + PI_STYLUS, &keys, sizeof keys);
    eidos_ui_press(key, 2);
}

/* A tap takes a message at once where the DS has it in view; the game's keys walk there first. */
static void kept_input(const u8 *w, u32 state)
{
    static int to = -1;
    static u32 at;
    const int top = (int)rd8(w, SL_TOP);
    int i, turned;

    for (i = 0; i < g_m.n_answer; i++) {
        if (clicked(&g_m.answer[i].spot)) {
            ui_taskmenu_tap(rdp(w, SL_MENU), i);
            return;
        }
    }
    if (state != KEPT_LIST) {
        to = -1;
        return;
    }
    for (i = 0; i < g_m.n; i++) {
        to = clicked(&g_m.item[i].spot) ? g_m.first + i : to;
    }
    turned = eidos_ui_wheel(ui_spot_box(&g_m.list));
    if (turned != 0) {
        eidos_ui_press(turned < 0 ? BW_KEY_UP : BW_KEY_DOWN, 1);
    } else if (to >= top && to < top + 3) {
        (void)tap_at(100, 48 * (to - top) + 32);
        to = -1;
    } else if (to >= 0 && g_seen - at >= 4u) {
        at = g_seen;
        eidos_ui_press(to < top ? BW_KEY_UP : BW_KEY_DOWN, 1);
    }
}

static int line_input(u8 *w)
{
    const u32 mode = rd32(w, PI_MODE);
    int i;

    for (i = 0; i < g_m.n_piece; i++) {
        if (g_m.piece[i].place >= 0 && clicked(&g_m.piece[i].spot)) {
            u8 r[8] = { 0 };

            if (mode < 2u) {
                return tap_at(mode == 0u ? 128 : g_m.piece[i].place != 0 ? 184 : 72, 24);
            }
            if (ov110_PMS_INPUT_VIEW_SetEditText != NULL && rdp(w, PI_VIEW) != NULL) {
                ov110_PMS_INPUT_VIEW_SetEditText((struct PmsInputView *)rdp(w, PI_VIEW), r, (u8)g_m.piece[i].place);
                return tap_at((r[2] + r[3]) / 2, (r[0] + r[1]) / 2);
            }
        }
    }
    for (i = 0; i < g_m.n_type; i++) {
        if (clicked(&g_m.kind[i].spot)) {
            return tap_at(24 * (i + 1) + 12, FOOT_Y);
        }
    }
    if (g_m.n_type > 0 && (clicked(&g_m.prev) || clicked(&g_m.next))) {
        return tap_at(clicked(&g_m.prev) ? PREV_X : NEXT_X, TURN_Y);
    }
    if (clicked(&g_m.confirm.spot)) {
        return tap_at(BUTTON_X, CONFIRM_Y);
    }
    return clicked(&g_m.quit.spot) ? tap_at(BUTTON_X, FOOT_Y) : 0;
}

static int input(u8 *w)
{
    int i, turned;

    switch (g_m.step) {
    case UI_WORDS_LINE:
        return line_input(w);
    case UI_WORDS_GROUP:
        for (i = 0; i < UI_WORDS_GROUPS; i++) {
            if (clicked(&g_m.group[i].spot)) {
                return tap_at(80 * (i % 3) + 48, 24 * (i / 3) + 64);
            }
        }
        return 0;
    case UI_WORDS_LETTER:
        for (i = 0; i < g_m.n_key; i++) {
            if (clicked(&g_m.key[i].spot)) {
                return tap_at(KEY_X + KEY_STEP * g_m.key[i].x + 16, KEY_STEP * (g_m.key[i].y + 1) + 56);
            }
        }
        if (clicked(&g_m.show.spot) || clicked(&g_m.erase.spot)) {
            return tap_at(clicked(&g_m.show.spot) ? SHOW_X : ERASE_X, FOOT_Y);
        }
        return 0;
    default:
        for (i = 0; i < g_m.n; i++) {
            if (clicked(&g_m.item[i].spot)) {
                return tap_at(112 * (i % 2) + 67, 24 * (i / 2) + 24);
            }
        }
        turned = eidos_ui_wheel(ui_spot_box(&g_m.list));
        if (turned != 0) {
            key_now(w, turned < 0 ? BW_KEY_UP : BW_KEY_DOWN);
        }
        return turned != 0;
    }
}

static void hints_fill(void)
{
    UiPageHints *h = &g_m.hints;

    h->n = 0;
    h->right = "";
    h->right_button = 0;
    if (g_m.step == UI_WORDS_KEPT) {
        ui_page_hint(h, "A", ui_tr("Choose"));
        ui_page_hint(h, "B", ui_tr("Back"));
        ui_page_hint(h, ui_page_list_arrows(), ui_tr("Move"));
        return;
    }
    ui_page_hint(h, "A", ui_tr("Choose"));
    ui_page_hint(h, "B", ui_tr(g_m.step == UI_WORDS_LETTER ? "Erase" : g_m.step == UI_WORDS_LINE ? "Quit" : "Back"));
    if (g_m.step == UI_WORDS_LINE) {
        ui_page_hint(h, "START", ui_tr("Confirm"));
        if (g_m.n_type > 0) {
            ui_page_hint(h, "Left Right", ui_tr("Sentence"));
        }
    } else if (g_m.step != UI_WORDS_CHOOSE) {
        ui_page_hint(h, "SELECT", ui_tr(g_m.step == UI_WORDS_GROUP ? "Letters" : "Groups"));
    }
}

static void input_labels(const u8 *w, UiWordsPage *m)
{
    static const char *const k_kind[UI_WORDS_TYPES] = { "Greeting", "Battle", "Victory", "Defeat", "Union Room" };
    int i;

    m->n_answer = 0;
    m->prompt = help_line(w);
    m->n_type = rd32(w, PI_MODE) == 2u && (PMSI_PARAM_HasInitialSentence == NULL || PMSI_PARAM_HasInitialSentence(rdp(w, PI_PARAM)) == 0)
                    ? UI_WORDS_TYPES : 0;
    m->type = (int)rd16(w, PI_SENTENCE);
    for (i = 0; i < UI_WORDS_TYPES; i++) {
        m->kind[i].label = ui_tr(k_kind[i]);
        m->kind[i].on = 1;
    }
    m->confirm.label = ui_game_line(2, BANK_HELP, 14);
    m->confirm.on = finished();
    m->quit.label = ui_game_line(2, BANK_HELP, 15);
    m->quit.on = 1;
    m->show.label = ui_game_line(2, BANK_HELP, 18);
    m->erase.label = ui_game_line(2, BANK_HELP, 19);
}

static void words_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8];
    int input_runs;
    u8 *w = words_work(&input_runs);
    UiWordsPage *m = &g_m;
    int hint, ready;

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    if (w == NULL) {
        return;
    }
    if (g_seen == 0u || in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        m->prompt = m->typed = m->found = "";
        m->cur = -1;
        g_opened = g_step_at = g_cur_at = in->frame;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, ui_tr("EASY CHAT"), "", clock, (int)sizeof clock);
    ready = input_runs ? step_read(w) : kept_read(w, g_kept_state);
    m->step_age = in->frame - g_step_at;
    m->cur_age = in->frame - g_cur_at;
    if (input_runs) {
        input_labels(w, m);
    }
    hints_fill();
    drawing()(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if (!ready) {
        return;
    }
    if (!input_runs) {
        if (hint >= 0) {
            eidos_ui_press(m->hints.hint[hint].key[0] == 'A' ? BW_KEY_A : m->hints.hint[hint].key[0] == 'B' ? BW_KEY_B
                           : ui_page_hint_side(&m->hints.hint[hint]) < 0 ? BW_KEY_UP : BW_KEY_DOWN, 2);
        } else if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        } else {
            kept_input(w, g_kept_state);
        }
        return;
    }
    if (rdp(w, PI_SUB) != NULL) {
        return;
    }
    if (hint >= 0) {
        const char *k = m->hints.hint[hint].key;

        if (k[0] == 'B' && m->step == UI_WORDS_LINE) {
            (void)tap_at(BUTTON_X, FOOT_Y);
        } else if (k[0] == 'S' && k[1] == 'E') {
            (void)tap_at(SWITCH_X, FOOT_Y);
        } else if (k[0] == 'L') {
            key_now(w, ui_page_hint_side(&m->hints.hint[hint]) < 0 ? BW_KEY_LEFT : BW_KEY_RIGHT);
        } else {
            key_now(w, k[0] == 'A' ? BW_KEY_A : k[0] == 'B' ? BW_KEY_B : BW_KEY_START);
        }
    } else if (!input(w) && eidos_ui_right_click()) {
        key_now(w, BW_KEY_B);
    }
    if (in->frame - g_tapped > 3u * TAP_FRAMES && rd32(w, PI_STATE) <= 2u && rd32(w, PI_STYLUS) != 0u) {
        const u32 keys = 0u;                    /* the next key counts at once */

        memcpy(w + PI_STYLUS, &keys, sizeof keys);
    }
}

static const EidosUiRecipe recipe_words = { "easy-chat", words_match, words_run, NULL, 0 };

const EidosUiRecipe *const ui_recipes_words[] = { &recipe_words };
const u32 ui_recipes_words_count = 1;
