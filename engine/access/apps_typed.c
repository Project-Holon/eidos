/*
 * engine/access/apps_typed.c -- the screens where words are put together or
 * read: the easy chat input (overlay 110), the mail and the mailbox (overlay
 * 136), the words after a lost battle, and whatever screen has no reader, by what the game prints on it.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_words.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "offsets.h"
#include "overlay_image.h"
#include "ui.h"
#include "ui_lang.h"

struct MailEditProc;
struct MailToolProc;
struct MailBoxProc;
struct MailArgs;
struct PmsInput;
struct Proc;
struct PmsData;
struct PmsiSearch;
struct Cursor;

extern int bw_overlay_is_loaded(u32 id);
extern int ov136_MAILTOOL_ProcMain(int unused, u32 *state, struct MailArgs *args, struct MailToolProc *proc)
    __attribute__((weak));
extern int ov136_MAILSYS_ProcMain(void *a, void *b, void *c, struct MailEditProc *proc) __attribute__((weak));
extern int ov136_MB_SEQ_ProcMain(void *procSys, int *state, void *unused, struct MailBoxProc *p) __attribute__((weak));
extern int ov110_PMS_INPUT_ProcMain(struct Proc *proc, int unused, int args, struct PmsInput *input) __attribute__((weak));
extern int ov110_PMS_INPUT_HandleMenu(struct PmsInput *input, unsigned int *state) __attribute__((weak));
extern int ov110_PMS_INPUT_HandleBrowse(struct PmsInput *input, unsigned int *state) __attribute__((weak));
extern int ov110_PMS_INPUT_HandleWordList(struct PmsInput *input, unsigned int *state) __attribute__((weak));
extern u16 ov110_PMSI_SEARCH_GetKeyChar(u32 i) __attribute__((weak));
extern u16 ov110_PMSI_SEARCH_GetResultWordId(struct PmsiSearch *s, u32 resultIndex) __attribute__((weak));
extern u8 ov110_PMSI_SEARCH_GetInputCount(struct PmsiSearch *s) __attribute__((weak));
extern u8 ov110_PMSI_SEARCH_HasResults(struct PmsiSearch *s) __attribute__((weak));
extern int PMS_WORD_SplitWordId(u32 v, u32 *bankIndex, u32 *wordIndex) __attribute__((weak));
extern void *PMSI_PARAM_ToString(const struct PmsData *sentence, unsigned int heapId) __attribute__((weak));
extern void STRBUF_Delete(void *strbuf) __attribute__((weak));
extern u8 CURSOR_MOVE_GetCurrent(struct Cursor *obj) __attribute__((weak));

#define PLAIN_SETTLE 12u        /* frames printed words stand before they are said */

/* ------------------------------------------------------------------ */
/* Which program                                                       */
/* ------------------------------------------------------------------ */

/* A program's main step is `fn` (its ProcData: init, main, end). */
int app_proc_runs(const void *proc, const void *fn)
{
    const void *data = proc != NULL ? rdp(proc, PROC_DATA) : NULL;
    const u32 word = data != NULL ? rd32(data, 4) : 0u;

    return fn != NULL && word != 0u && ((uintptr_t)word == (uintptr_t)fn || (const void *)bw_ovl_code_entry(word) == fn);
}

/* The mail's programs run inside each other: the mailbox opens the mail, the
 * mail its editor or the easy chat.  The innermost one's work, and in `kind`
 * which it is. */
enum { T_NONE, T_BOX, T_MAIL, T_WORDS };

static const void *g_box;       /* the mailbox's program */

static const u8 *typed_now(int *kind)
{
    const void *proc = ui_game_proc();
    int depth;

    *kind = T_NONE;
    for (depth = 0; proc != NULL && depth < 4 && rd32(proc, PROC_SEQ) >= PROC_SEQ_MAIN; depth++) {
        const int ov = rds32(proc, PROC_OVERLAY);
        const u8 *w = (const u8 *)rdp(proc, PROC_WORK);

        if (w == NULL || (ov != 110 && ov != 136 && ov != -1)) {
            return NULL;
        }
        /* (the mail starts the easy chat as a program of its own overlay, -1) */
        if (ov == 110 || (ov == -1 && bw_overlay_is_loaded(110)
                          && app_proc_runs(proc, (const void *)ov110_PMS_INPUT_ProcMain))) {
            if (!app_proc_runs(proc, (const void *)ov110_PMS_INPUT_ProcMain)) {
                return NULL;            /* the list of messages kept (PMS_SELECT) */
            }
            *kind = T_WORDS;
            return w;
        }
        if (!bw_overlay_is_loaded(136)) {
            return NULL;
        }
        if (app_proc_runs(proc, (const void *)ov136_MAILSYS_ProcMain)) {
            *kind = T_MAIL;
            return w;
        }
        if (app_proc_runs(proc, (const void *)ov136_MB_SEQ_ProcMain)) {
            const void *child = rdp(w, MB_PROCSYS) != NULL ? ui_procsys_top(rdp(w, MB_PROCSYS)) : NULL;

            if (child == NULL) {
                g_box = proc;
                *kind = T_BOX;
                return w;
            }
            proc = child;
        } else if (app_proc_runs(proc, (const void *)ov136_MAILTOOL_ProcMain)) {
            proc = rdp(w, MTP_PROCSYS) != NULL ? ui_procsys_top(rdp(w, MTP_PROCSYS)) : NULL;
        } else {
            return NULL;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* A sentence's words                                                  */
/* ------------------------------------------------------------------ */

/* Made by the game, on its thread and heap: ready a frame after it was asked. */
static struct {
    u16 want[4];                /* PmsData: type, sentence, two words */
    u16 have[4];
    char text[200];
    int busy, valid;
} g_line;

static void line_make(void *arg)
{
    void *sb = PMSI_PARAM_ToString((const struct PmsData *)(const void *)g_line.want, 1);
    UiTextTags tags = { NULL, 0, NULL, NULL, NULL, NULL };
    char raw[256];

    (void)arg;
    tags.any = ui_tr("blank");
    raw[0] = '\0';
    if (sb != NULL) {
        /* (a place with no word yet is a tag that stays in the text) */
        (void)ui_utf8_tags((const u16 *)(const void *)((const u8 *)sb + 8), (int)rd16(sb, 2), raw, (int)sizeof raw,
                           UI_TEXT_LINES, &tags);
        if (STRBUF_Delete != NULL) {
            STRBUF_Delete(sb);
        }
    }
    (void)acc_clean(raw, g_line.text, (int)sizeof g_line.text);
    if (tags.any[0] != '\0') {
        /* an empty place is two tags: one word for both */
        char twice[64];
        const int n = (int)strlen(tags.any);
        char *p;

        snprintf(twice, sizeof twice, "%s%s", tags.any, tags.any);
        while ((p = strstr(g_line.text, twice)) != NULL) {
            memmove(p, p + n, strlen(p + n) + 1);
        }
    }
    memcpy(g_line.have, g_line.want, sizeof g_line.have);
    g_line.valid = 1;
    g_line.busy = 0;
}

/* The sentence as a line; NULL: ask again next frame. */
static const char *sentence(const u8 *pms)
{
    if (g_line.busy) {
        return NULL;
    }
    if (g_line.valid && memcmp(g_line.have, pms, sizeof g_line.have) == 0) {
        return g_line.text;
    }
    if (rd16(pms, 0) >= 7u || PMSI_PARAM_ToString == NULL) {
        return "";                      /* no sentence there */
    }
    memcpy(g_line.want, pms, sizeof g_line.want);
    g_line.busy = 1;
    if (!eidos_ui_game_call(line_make, NULL)) {
        g_line.busy = 0;
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* The easy chat input                                                 */
/* ------------------------------------------------------------------ */

/*
 * PmsInput (ov110/pms_input_types.h): inputMode 0x04 (0 one word, 1 two, 2 a
 * sentence), sentence 0x08, words 0x10, data 0x18, search 0x1C, handlerState
 * 0x20, handler 0x24, subHandler 0x30, cancelSelected 0x48, wordSlot 0x4A,
 * cursorPos 0x4C, the word list 0x54 (topRow, itemCount +4, column +6, row
 * +7, barFocused +0x0C), wordSlotCount 0x68, browseMode 0x69 (1: by letter).
 * PmsInputData: wordSys 0x04, categoryCount 0x08, categoryStart 0x38,
 * categoryWords 0x68; PmsWordSys: the open banks 0x04.
 */
#define PMS_BANK      146
#define PMS_GROUPS    145
#define POS_LIST      252
#define POS_ERASE     253
#define POS_BACK      254

typedef struct Easy {
    int where;                  /* 0 the words, 1 the buttons, 2 groups, 3 letters, 4 the list */
    int at, slot, cancel, count;
    u16 word[4];
} Easy;

static Easy g_easy;

static int easy_read(const u8 *w, Easy *e)
{
    const void *h = rdp(w, PI_HANDLER);
    const u32 state = rd32(w, PI_STATE), mode = rd32(w, PI_MODE);

    memset(e, 0, sizeof *e);
    if (mode > 2u || rdp(w, PI_SUBHANDLER) != NULL) {
        return 0;               /* it opens, or it asks whether to end: a list of the game's */
    }
    e->slot = (int)rd16(w, PI_SLOT);
    e->cancel = rd16(w, PI_CANCEL) != 0;
    memcpy(e->word, w + (mode == 2u ? PI_SENTENCE : PI_WORDS), mode == 2u ? 8u : 4u);
    if (h == (const void *)ov110_PMS_INPUT_HandleMenu) {
        const u32 button_state = mode == 2u ? 2u : 1u;

        if (state > button_state || (mode == 2u && state == 0u)) {
            return 0;
        }
        e->where = state == button_state;
        e->count = mode == 2u ? (int)rd8(w, PI_SLOTS) : (int)mode + 1;
        return 1;
    }
    e->at = (int)rd16(w, PI_CURSOR);
    if (h == (const void *)ov110_PMS_INPUT_HandleBrowse) {
        e->where = rd8(w, PI_BROWSE) != 0u ? 3 : 2;
        return state == 0u;
    }
    if (h == (const void *)ov110_PMS_INPUT_HandleWordList) {
        e->where = 4;
        e->count = (int)rd16(w, PI_LIST_CELLS) - 2;              /* (two empty cells stand under the last word) */
        e->at = rd16(w, PI_LIST_BACK) != 0u ? -1 : 2 * (int)(rd16(w, PI_LIST_ROW) + rd8(w, PI_LIST_Y)) + (int)rd8(w, PI_LIST_X);
        return state <= 1u;
    }
    return 0;
}

static void word_text(const u8 *data, u32 id, char *out, int cap)
{
    const u8 *sys = data != NULL ? (const u8 *)rdp(data, PID_WORDSYS) : NULL;
    u32 bank = 0, line = 0;
    char raw[96];

    out[0] = '\0';
    if (id == 0xFFFFu || sys == NULL || PMS_WORD_SplitWordId == NULL || !PMS_WORD_SplitWordId(id, &bank, &line) || bank > 12u) {
        return;
    }
    (void)ui_open_bank_text(rdp(sys, PWS_BANKS + 4u * bank), line, raw, (int)sizeof raw, 0);
    (void)acc_clean(raw, out, cap);
}

/* The word i of the list: of the group, or of the letters typed. */
static u32 list_word(const u8 *w, int i)
{
    const u8 *data = (const u8 *)rdp(w, PI_DATA), *search = (const u8 *)rdp(w, PI_SEARCH);

    if (rd8(w, PI_BROWSE) == 0u) {
        const u32 group = rd16(w, PI_CURSOR);

        return data != NULL && group < 12u ? rd16(data, PID_WORDS + 2u * (rd32(data, PID_STARTS + 4u * group) + (u32)i)) : 0xFFFFu;
    }
    if (search == NULL || ov110_PMSI_SEARCH_GetResultWordId == NULL) {
        return 0xFFFFu;
    }
    return ov110_PMSI_SEARCH_GetResultWordId((struct PmsiSearch *)(uintptr_t)search, (u32)i);
}

static const char *group_name(const u8 *w, int cell)
{
    /* sPmsivCategoryLabelIds: which name of the bank stands in which cell */
    static const u8 k_name[12] = { 0, 1, 2, 3, 11, 5, 12, 6, 7, 8, 10, 9 };
    const u8 *data = (const u8 *)rdp(w, PI_DATA);

    if (cell < 0 || cell > 11 || data == NULL) {
        return "";
    }
    return ui_game_line(2, PMS_GROUPS, rd32(data, PID_COUNTS + 4u * (u32)cell) != 0u ? k_name[cell] : 13u);
}

/* What is under the cursor. */
static void easy_part(AccLine *l, const u8 *w, const Easy *e)
{
    const u8 *data = (const u8 *)rdp(w, PI_DATA);
    const u32 mode = rd32(w, PI_MODE);
    char text[96];

    switch (e->where) {
    case 0:
        if (e->slot < 2) {
            word_text(data, e->word[(mode == 2u ? 2 : 0) + e->slot], text, (int)sizeof text);
            acc_part(l, "%s", e->count > 0 ? (text[0] != '\0' ? text : ui_tr("empty")) : ui_tr("no words to fill in"));
        }
        if (e->count > 1) {
            acc_part(l, ui_trf("word %d of %d"), e->slot + 1, e->count);
        }
        break;
    case 1:
        acc_part(l, "%s", ui_game_line(2, PMS_BANK, e->cancel ? 15 : 14));
        break;
    case 2:
        if (e->at == POS_BACK) {
            acc_part(l, "%s", ui_tr("Back"));
        } else {
            acc_part(l, "%s", group_name(w, e->at));
            acc_part(l, ui_trf("%d of %d"), e->at + 1, 12);
        }
        break;
    case 3:
        if (e->at <= 26 && ov110_PMSI_SEARCH_GetKeyChar != NULL) {
            const u16 key = ov110_PMSI_SEARCH_GetKeyChar((u32)e->at);

            (void)ui_utf8(&key, 1, text, (int)sizeof text, 0);
            acc_part(l, "%s", text);
        } else {
            acc_part(l, "%s", e->at == POS_LIST ? ui_tr("the words found") : e->at == POS_ERASE ? ui_tr("erase a letter") : ui_tr("Back"));
        }
        break;
    default:
        if (e->at < 0 || e->at >= e->count) {
            acc_part(l, "%s", e->at < 0 ? ui_tr("Back") : ui_tr("empty"));
            break;
        }
        word_text(data, list_word(w, e->at), text, (int)sizeof text);
        acc_part(l, "%s", text);
        acc_part(l, ui_trf("%d of %d"), e->at + 1, e->count);
        break;
    }
}

/* The game's line on its upper screen (PMS_INPUT_VIEW's message). */
static const char *easy_prompt(const u8 *w, const Easy *e)
{
    const u32 line = e->where <= 1 ? (rd32(w, PI_MODE) == 2u ? 22u : 23u) : e->where == 2 ? 27u : e->where == 3 ? 25u
                     : rd8(w, PI_BROWSE) != 0u ? 26u : 24u;

    return ui_game_line(2, PMS_BANK, line);
}

static u8 letters_typed(const u8 *w)
{
    const void *s = rdp(w, PI_SEARCH);

    return s != NULL && ov110_PMSI_SEARCH_GetInputCount != NULL
           ? ov110_PMSI_SEARCH_GetInputCount((struct PmsiSearch *)(uintptr_t)s) : 0;
}

static void easy_poll(int entering, const u8 *w)
{
    static int told, letters;
    const char *line = "";
    AccLine l;
    Easy e;
    int typed;

    if (entering) {
        told = 0;
    }
    if (!easy_read(w, &e)) {
        return;
    }
    typed = e.where == 3 ? (int)letters_typed(w) : 0;
    if (told && memcmp(&e, &g_easy, sizeof e) == 0 && typed == letters) {
        return;
    }
    if (rd32(w, PI_MODE) == 2u && e.where <= 1 && (!told || memcmp(e.word, g_easy.word, sizeof e.word) != 0)) {
        line = sentence((const u8 *)e.word);
        if (line == NULL) {
            return;             /* the game puts it together first */
        }
    }
    acc_line_start(&l);
    if (!told || (e.where != g_easy.where && e.where + g_easy.where != 1)) {
        acc_part(&l, "%s", easy_prompt(w, &e));
    }
    acc_part(&l, "%s", line);
    if (told && e.where == 3 && g_easy.where == 3 && typed != letters && ov110_PMSI_SEARCH_HasResults != NULL && rdp(w, PI_SEARCH) != NULL) {
        acc_part(&l, ui_trf("%d words found"), (int)ov110_PMSI_SEARCH_HasResults((struct PmsiSearch *)rdp(w, PI_SEARCH)));
    } else {
        easy_part(&l, w, &e);
    }
    acc_line_say(&l, ACC_NOW);
    if (!told && e.where == 0 && rd32(w, PI_MODE) == 2u) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{LEFT} and {RIGHT}: another sentence. {A}: choose the word. {START}: to the buttons.")));
    } else if (!told || (e.where == 2 && g_easy.where < 2)) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr(e.where == 2 ? "{SELECT}: find a word by its letters." : "{A}: choose the word. {START}: to the buttons.")));
    }
    told = 1;
    letters = typed;
    g_easy = e;
}

/* ------------------------------------------------------------------ */
/* A mail                                                              */
/* ------------------------------------------------------------------ */

/*
 * MailEditProc (ov136/mail_types.h): step 0x04 (3: it takes input), mode 0x0B
 * (0 a mail to read, 1 one being written, 2 and 3 its questions), cursor 0x16
 * (0 to 2 the sentences, 3 the closing word, 4 and 5 the buttons), draft
 * 0x1C.  MailDraft: writerName 0x0C, message[3] 0x16 (8 bytes each),
 * messageId 0x32, the closing word.
 */
static int g_piece = -1;        /* reading: the next piece to say; -1 done */
static char g_letter[5][300];   /* its sentences, the closing word, the writer */

static const char *closing_word(const u8 *draft)
{
    u8 pms[8];
    const u16 one[4] = { 6, 0, rd16(draft, MD_CLOSING), 0xFFFF };

    if (one[2] == 0xFFFFu) {
        return "";
    }
    memcpy(pms, one, sizeof pms);
    return sentence(pms);
}

static void mail_poll(int entering, const u8 *w)
{
    static int cursor;
    static AccLine whole;
    const u8 *d = (const u8 *)rdp(w, ME_DRAFT);
    const char *text;
    char name[64];
    AccLine l;
    int at;

    if (entering) {
        g_piece = 0;
        cursor = -1;
        acc_line_start(&whole);
        acc_part(&whole, "%s", ui_tr("Mail"));
    }
    if (d == NULL || rd32(w, ME_STEP) != 3u) {
        return;
    }
    if (rd8(w, ME_MODE) == 0u) {
        /* the letter, a sentence a frame as the game puts them together; the first is said */
        if (g_piece < 0) {
            return;
        }
        text = g_piece < 3 ? sentence(d + MD_MESSAGE + 8 * g_piece) : closing_word(d);
        if (text == NULL) {
            return;
        }
        snprintf(g_letter[g_piece], sizeof g_letter[0], "%s", text);
        if (++g_piece > 3) {
            (void)ui_strbuf_utf8(rdp(d, MD_WRITER), name, (int)sizeof name, 0);
            g_letter[4][0] = '\0';
            if (name[0] != '\0') {
                acc_part(&whole, ui_trf("from %s"), name);
                snprintf(g_letter[4], sizeof g_letter[0], ui_trf("from %s"), name);
            }
            acc_part(&whole, "%s", g_letter[0]);
            acc_line_say(&whole, ACC_NOW);
            acc_lines_hint();
            acc_say(ACC_QUEUE, acc_keys(ui_tr("{B}: put it away.")));
            g_piece = -1;
        }
        return;
    }
    at = (int)rd8(w, ME_CURSOR);
    if (rd8(w, ME_MODE) != 1u || at == cursor || at > 5) {
        return;                         /* (the questions are the game's lists) */
    }
    text = at < 3 ? sentence(d + MD_MESSAGE + 8 * at) : at == 3 ? closing_word(d) : ui_game_line(2, 60, (u32)at - 4u);
    if (text == NULL) {
        return;
    }
    acc_line_start(&l);
    if (cursor < 0) {
        acc_part(&l, "%s", ui_tr("Writing a mail"));
        acc_part(&l, "%s", ui_game_line(2, 60, 2));
    }
    if (at < 4) {
        acc_part(&l, "%s", at < 3 ? ui_tr("sentence") : ui_tr("closing word"));
        acc_part(&l, "%s", text[0] != '\0' ? text : ui_tr("empty"));
    } else {
        acc_part(&l, "%s", text);
    }
    acc_part(&l, ui_trf("%d of %d"), at + 1, 6);
    acc_line_say(&l, ACC_NOW);
    cursor = at;
}

/* ------------------------------------------------------------------ */
/* The mailbox of the PC                                               */
/* ------------------------------------------------------------------ */

/*
 * MailBoxProc: view 0x08, page 0x1C.  MailBoxView: win 0x44 (from 2 on the
 * list's names, ten a page), select 0x294, listIndex 0x2E8 (0xFF none),
 * mailCount 0x2FC.  Its program's step: 9 the list, 15 a mail lies open.
 */
static void box_poll(int entering, const u8 *w)
{
    static int last, told;
    static u32 seq, still, from;        /* prints: the last, how long ago, before a mail opened */
    const u8 *v = (const u8 *)rdp(w, MB_VIEW);
    void *select = v != NULL ? rdp(v, MBV_SELECT) : NULL;
    int at, page, count;
    char name[120];
    AccLine l;

    told = entering ? 0 : told;
    if (select == NULL || CURSOR_MOVE_GetCurrent == NULL) {
        return;
    }
    if (rd32(g_box, PROC_SUBSEQ) == 0x0Fu) {
        /* a mail lies open: its sentences are printed one after the other */
        still = acc_print_seq() == seq ? still + 1 : 0;
        seq = acc_print_seq();
        if (last != -2 && still == PLAIN_SETTLE) {
            static char open[900];

            if (acc_print_after(from, open, (int)sizeof open) > 0) {
                acc_say(ACC_NOW, open);
            }
            last = -2;
        }
        return;
    }
    if (rd32(g_box, PROC_SUBSEQ) != 9u) {
        return;                         /* (what to do with the mail: the game's list) */
    }
    from = acc_print_seq();
    page = (int)rd16(w, MB_PAGE);
    count = (int)rd16(v, MBV_COUNT);
    at = 100 * page + (int)CURSOR_MOVE_GetCurrent((struct Cursor *)select);
    if (told && at == last) {
        return;
    }
    last = at;
    at %= 100;
    acc_line_start(&l);
    if (!told) {
        acc_part(&l, "%s", ui_game_line(2, 59, 0));
        acc_part(&l, ui_trf("%d mails"), count);
    }
    if (at > 9) {
        acc_part(&l, "%s", ui_tr("Back"));
    } else if (10 * page + at < count) {
        (void)acc_print_window(rdp(v, MBV_WINS + 4u * (u32)(2 + 10 * page + at)), name, (int)sizeof name);
        acc_part(&l, ui_trf("from %s"), name);
        acc_part(&l, ui_trf("%d of %d"), 10 * page + at + 1, count);
    } else {
        acc_part(&l, "%s", ui_tr("empty"));
    }
    acc_line_say(&l, ACC_NOW);
    told = 1;
}

static int typed_match(void)
{
    int kind;

    return typed_now(&kind) != NULL;
}

static int g_kind;

static void typed_poll(int entering)
{
    int kind;
    const u8 *w = typed_now(&kind);
    const int fresh = entering || kind != g_kind;

    g_kind = kind;
    if (kind == T_WORDS) {
        easy_poll(fresh, w);
    } else if (kind == T_MAIL) {
        mail_poll(fresh, w);
    } else if (kind == T_BOX) {
        box_poll(fresh, w);
    }
}

static void typed_leave(void)
{
    g_kind = T_NONE;
}

/* A mail that is read, by its sentences.  The rest say what they are on. */
static void typed_lines(void)
{
    int kind, i;
    const u8 *w = typed_now(&kind);

    for (i = 0; kind == T_MAIL && w != NULL && rd8(w, ME_MODE) == 0u && g_piece < 0 && i < 5; i++) {
        acc_lines_text(g_letter[i]);
    }
}

const AccScreen app_screen_typed = { "typed", typed_match, typed_poll, typed_leave, typed_lines };

/* ------------------------------------------------------------------ */
/* Any other screen: what the game prints                              */
/* ------------------------------------------------------------------ */

/*
 * A program of the game with no reader and no screen of the interface's own.
 * Its words are said once they have stood for a moment, then each new one.
 * What is typed letter by letter is message.c's, a list front_choice.c's.
 */
#define PLAIN_START  30u        /* a screen that passes by says nothing */
#define PLAIN_BLANK  180u       /* nothing printed by now: a picture      */

/* The program on top: the game's, or before a save is loaded the one the title
 * menu opened (its own programs, overlays 88 and 179, have readers). */
static const void *plain_proc(void)
{
    const void *proc = ui_game_proc();
    int ov;

    if (proc != NULL || ui_game_system() != NULL) {
        return proc;
    }
    proc = ui_procsys_top(ui_root_procsys());
    ov = proc != NULL ? rds32(proc, PROC_OVERLAY) : -1;
    return ov == 88 || ov == 179 ? NULL : proc;
}

static int plain_match(void)
{
    const char *scene = eidos_ui_enabled() ? eidos_ui_scene_name() : "";
    const void *proc = plain_proc();

    if (acc_battle_on()) {
        return 0;
    }
    if (eidos_ui_enabled() && strcmp(scene, "fallback") != 0 && strcmp(scene, "lower-only") != 0) {
        return 0;
    }
    return proc != NULL && ui_game_field() == NULL && rds32(proc, PROC_OVERLAY) >= 0 && rd32(proc, PROC_SEQ) == PROC_SEQ_MAIN;
}

static u32 g_plain_from, g_plain_seen, g_plain_still, g_plain_age;
static const void *g_plain_proc;

static void plain_poll(int entering)
{
    static char text[1500], lit[300];
    static u32 messages;
    char button[300];
    const void *proc = plain_proc();
    const u32 now = acc_print_seq();

    if (proc != g_plain_proc) {
        g_plain_proc = proc;
        g_plain_from = g_plain_age = 0;     /* all that stands: the programs before took theirs with them */
        lit[0] = '\0';
        messages = acc_message_count();
    } else if (entering) {
        g_plain_from = 0;
        lit[0] = '\0';
    }
    g_plain_age++;
    g_plain_still = now == g_plain_seen ? g_plain_still + 1u : 0u;
    g_plain_seen = now;
    if (g_plain_age < PLAIN_START) {
        return;
    }
    if (g_plain_age == PLAIN_BLANK && acc_message_count() == messages && acc_print_after(0, text, (int)sizeof text) == 0
        && acc_button_text(button, (int)sizeof button) == 0) {
        /* a picture: better said than taken for a game that hangs */
        if (rds32(proc, PROC_OVERLAY) == 224) {
            acc_say(ACC_QUEUE, ui_tr("The Battle Subway's map, a picture of its lines."));
            acc_say(ACC_QUEUE, acc_keys(ui_tr("{B}: put it away.")));
        } else {
            acc_say(ACC_QUEUE, ui_tr("A screen without words."));
        }
    }
    if (now == g_plain_from) {
        /* the keys on one of the game's buttons */
        if (acc_button_text(button, (int)sizeof button) > 0 && strcmp(button, lit) != 0) {
            snprintf(lit, sizeof lit, "%s", button);
            acc_say(ACC_NOW, lit);
        }
        return;
    }
    if (g_plain_still < PLAIN_SETTLE) {
        return;
    }
    if (acc_print_after(g_plain_from, text, (int)sizeof text) > 0) {
        acc_say(ACC_QUEUE, text);
        if (acc_button_text(lit, (int)sizeof lit) > 0) {
            acc_say(ACC_QUEUE, lit);
        }
    }
    g_plain_from = now;
}

const AccScreen app_screen_plain = { "plain", plain_match, plain_poll, NULL };

/* ------------------------------------------------------------------ */
/* After a lost battle                                                 */
/* ------------------------------------------------------------------ */

/* "... scurried to a Pokemon Center ...": white words on black, printed at
 * once while no map runs (ov010 SCRCMD_NETWORK_WhiteOutEventMain); it waits
 * for A. */
static int whiteout_match(void)
{
    return eidos_ui_enabled() && strcmp(eidos_ui_scene_name(), "whiteout") == 0;
}

static void whiteout_poll(int entering)
{
    static u32 seen, still, said;
    static int told;
    const u32 now = acc_print_seq();
    char text[600];

    if (entering) {
        said = now;             /* the battle's own words are not this screen's */
        told = 0;
    }
    still = now == seen ? still + 1u : 0u;
    seen = now;
    if (!told && still >= PLAIN_SETTLE && acc_print_after(said, text, (int)sizeof text) > 0) {
        told = 1;
        acc_say(ACC_QUEUE, text);
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{A}: go on.")));
    }
}

const AccScreen app_screen_whiteout = { "whiteout", whiteout_match, whiteout_poll, NULL };
