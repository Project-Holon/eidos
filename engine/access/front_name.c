/*
 * engine/access/front_name.c -- typing: the game's name entry (ov194) and
 * eidos's own keyboard (platform/port_keyboard.h).
 *
 * Both say the key under the cursor, each letter typed or deleted with the
 * whole text after it, and the page.  A hidden password's letters are never
 * said once typed, only that one was.
 *
 * NameinGraphicWork (ov194/namein_graphic_main.c), by the offsets of
 * ui/recipe_input.c: the text 0x68, its length 0x86, the cursor 0x1D4, the page 0x1FC, the shift 0x200, the
 * pages' letters 0x22C, the prompt box 0x230 (its string 0x1C), the arguments 0x2C4 (kind 0x00, most
 * letters 0x18), the step function 0x2A0.
 */
#include <stdio.h>
#include <string.h>

#include "dsmem.h"
#include "front.h"
#include "game_mem.h"
#include "game_text.h"
#include "input.h"
#include "offsets.h"
#include "port.h"
#include "port_keyboard.h"
#include "ui.h"
#include "ui_lang.h"

#define NAME_WEAK __attribute__((weak))

#define NW_TEXT     0x068u
#define NW_LENGTH   0x086u
#define NW_CURSOR   0x1D4u
#define NW_PAGE     0x1FCu
#define NW_SHIFT    0x200u
#define NW_PROMPT   0x24Cu
#define NW_MEMBERS  0x22Cu
#define NW_STEP     0x2A0u
#define NW_ARGS     0x2C4u
#define NAME_MAX_LETTERS 11

extern const void *eidos_ui_name_work(void);
extern int eidos_ui_name_back(void);
/* What a cell of the picker does: 1 types a letter, 2 to 5 the pages, then
 * these (NAMEIN_GRAPHIC_ComputeGridValue, _SymbolGetValue).  Worked out here:
 * the game's functions go through pointers it clears while it closes. */
enum { CELL_LETTER = 1, CELL_PAGE = 2, CELL_DELETE = 6, CELL_OK = 7, CELL_SHIFT = 8, CELL_SPACE = 9 };
extern void ov194_NAMEIN_GRAPHIC_CallbackWaitPrint(void *a, int *state, char *p) NAME_WEAK;
extern void ov194_NAMEIN_GRAPHIC_CallbackFadeOut(void *p, int *state) NAME_WEAK;
extern void ov194_NAMEIN_GRAPHIC_CallbackFinish(void *a, int unused, char *p) NAME_WEAK;
extern void ov194_NAMEIN_GRAPHIC_CallbackPauseSave(void *p, int *state, unsigned char *q) NAME_WEAK;

static const char *const k_page[4] = { "UPPER", "lower", "Others", "qwerty" };

/* ------------------------------------------------------------------ */
/* What both keyboards say                                             */
/* ------------------------------------------------------------------ */

/* The text as words: its letters together, a sign by its name. */
static void text_words(const u32 *t, int n, char *out, int cap)
{
    int i, at = 0, sign = 0;

    out[0] = '\0';
    for (i = 0; i < n && at + 24 < cap; i++) {
        char buf[8];
        const char *w = acc_front_char(t[i], buf, (int)sizeof buf);
        const int named = w != buf;

        if (t[i] == ' ' || t[i] == 0x3000u) {
            w = " ";
        } else if (at > 0 && out[at - 1] != ' ' && (named || sign)) {
            out[at++] = ' ';
        }
        at += snprintf(out + at, (size_t)(cap - at), "%s", w);
        sign = named && w[0] != ' ';
    }
}

/* What changed between two texts.  `hidden`: a password shown as dots. */
static void say_change(const u32 *was, int nw, const u32 *now, int nn, int most, int hidden)
{
    char word[8], all[256];
    const char *what;
    int at = 0, back = 0;
    AccLine l;

    while (at < nw && at < nn && was[at] == now[at]) {
        at++;
    }
    while (back < nw - at && back < nn - at && was[nw - 1 - back] == now[nn - 1 - back]) {
        back++;
    }
    acc_line_start(&l);
    if (nn == nw + 1) {
        what = hidden ? ui_tr("star") : acc_front_char(now[at], word, (int)sizeof word);
        acc_part(&l, "%s", what);
    } else if (nn == nw - 1) {
        what = hidden ? ui_tr("star") : acc_front_char(was[at], word, (int)sizeof word);
        acc_part(&l, ui_trf("%s deleted"), what);
    }
    if (nn == 0) {
        acc_part(&l, "%s", ui_tr("empty"));
    } else if (hidden) {
        acc_part(&l, ui_trf("%d typed"), nn);
    } else if (nn > 1 || nn != nw + 1) {
        text_words(now, nn, all, (int)sizeof all);
        acc_part(&l, "%s", all);
    }
    if (nn >= most && nn > nw) {
        acc_part(&l, "%s", ui_tr("no more room"));
    }
    acc_line_say(&l, ACC_NOW);
}

/* The PC keyboard types while the one-screen interface asks for letters; a gamepad chooses them. */
static void typing_hint(AccLine *l)
{
    if (acc_on_pad()) {
        acc_part(l, "%s", acc_keys(ui_tr("{A}: this letter. {B}: delete. {START}: to OK.")));
    } else if (eidos_ui_text_wanted()) {
        acc_part(l, "%s", ui_tr("Type on the keyboard, or choose keys with the arrows. Enter: OK. Backspace: delete"));
    }
}

/* ------------------------------------------------------------------ */
/* The game's name entry                                               */
/* ------------------------------------------------------------------ */

static struct {
    int gx, gy, page, shift, back, n;
    u32 text[NAME_MAX_LETTERS];
    char prompt[128], asked[128];     /* the box's words now, and the question */
} g_n;
static int g_n_wait;

static int name_match(void)
{
    const void *w = eidos_ui_name_work();

    return w != NULL && rdp(w, NW_ARGS) != NULL && rdp(w, NW_MEMBERS) != NULL && rdp(w, NW_PROMPT) != NULL;
}

/* What the cell under the cursor does (CELL_*), 0 nothing; `code` its letter. */
static unsigned cell_now(const u8 *w, u32 *code)
{
    const int x = rds32(w, NW_CURSOR), y = rds32(w, NW_CURSOR + 4u), page = rds32(w, NW_PAGE);
    const u8 *members = rdp(w, NW_MEMBERS), *grid;
    int gx = x;

    *code = 0;
    if (page < 0 || page > 3 || x < 0 || y < 0 || members == NULL) {
        return 0;
    }
    if (page == 3) {
        if (y == 0 && x == 10) return CELL_DELETE;
        if (y == 1 && x == 9) return CELL_OK;
        if (y == 2 && (x == 0 || x == 9)) return CELL_SHIFT;
        if (y == 3) return x < 4 ? CELL_PAGE + (unsigned)x : CELL_SPACE;
        gx = y == 2 ? x - 1 : x;
    } else if (y == 5) {
        return x <= 5 ? CELL_PAGE + (unsigned)x : 0u;
    }
    grid = rdp(members, 4u * (u32)(page < 3 ? page : 3 + (rds32(w, NW_SHIFT) & 1)));
    if (grid == NULL || !bw_ds_game_ptr(grid) || gx >= (int)rd16(grid, 0) || y >= (int)rd16(grid, 2)) {
        return 0;
    }
    *code = rd16(grid, 4u + 2u * ((u32)y * rd16(grid, 0) + (u32)gx));
    return CELL_LETTER;
}

/* The key under the cursor, "" when it is none. */
static const char *name_key(const u8 *w, char *buf, int cap)
{
    u32 code;
    const unsigned kind = cell_now(w, &code);

    if (eidos_ui_name_back()) {
        return ui_tr("BACK");
    }
    if (kind == CELL_LETTER) {
        return acc_front_char(code, buf, cap);
    }
    if (kind >= CELL_PAGE && kind < CELL_PAGE + 4u) {
        snprintf(buf, (size_t)cap, ui_trf("page %s"), ui_tr(k_page[kind - CELL_PAGE]));
        return buf;
    }
    return kind == CELL_DELETE ? ui_tr("DELETE") : kind == CELL_OK ? ui_tr("OK")
         : kind == CELL_SHIFT ? ui_tr("Shift") : kind == CELL_SPACE ? ui_tr("SPACE") : "";
}

/* The buttons that went down in the last moment.  A letter typed on the PC
 * keyboard moves the cursor and the page too, with no button, and only the
 * letter is said then. */
static u32 buttons_lately(void)
{
    static u32 at, mask;
    const u32 now = bw_input_frame_number();
    const u32 down = (eidos_ui_keys_pressed() | (~bw_io_read16(0x04000130u) & 0x3FFu)) & 0xFFFu;

    if (down != 0u) {
        at = now;
        mask = down;
    }
    return now - at < 20u ? mask : 0u;
}

/* The page's name; the qwerty page's letters are small or capital. */
static void page_part(AccLine *l, int page, int shift)
{
    acc_part(l, "%s", ui_tr(k_page[page & 3]));
    if (page == 3 && shift) {
        acc_part(l, "%s", ui_tr(k_page[0]));
    }
}

static void prompt_of(const u8 *w, char *out, int cap)
{
    const u8 *sb = rdp(w, NW_PROMPT);
    char raw[256];

    out[0] = '\0';
    if (sb != NULL && bw_ds_game_ptr(sb)) {
        (void)ui_strbuf_utf8(sb, raw, (int)sizeof raw, UI_TEXT_LINES);
        (void)acc_clean(raw, out, cap);
    }
}

/* The name is taken: what the game types now is a message (message.c). */
static int name_done(const u8 *w)
{
    const void *fn = rdp(w, NW_STEP);

    return fn != NULL
           && (fn == (const void *)ov194_NAMEIN_GRAPHIC_CallbackWaitPrint
               || fn == (const void *)ov194_NAMEIN_GRAPHIC_CallbackFadeOut
               || fn == (const void *)ov194_NAMEIN_GRAPHIC_CallbackFinish
               || fn == (const void *)ov194_NAMEIN_GRAPHIC_CallbackPauseSave);
}

static void name_poll(int entering)
{
    const u8 *w = (const u8 *)eidos_ui_name_work(), *args;
    u32 text[NAME_MAX_LETTERS];
    char prompt[128], key[48], all[256];
    int gx, gy, page, shift, back, n, i, most, first, turned, moved;
    unsigned cell;
    u32 button, code;
    AccLine l;

    if (w == NULL || (args = rdp(w, NW_ARGS)) == NULL || name_done(w)) {
        return;
    }
    button = buttons_lately();
    first = acc_front_settled(&g_n_wait, entering);
    if (g_n_wait > 0) {
        return;
    }
    gx = rds32(w, NW_CURSOR);
    gy = rds32(w, NW_CURSOR + 4u);
    page = rds32(w, NW_PAGE);
    shift = rds32(w, NW_SHIFT) & 1;
    back = eidos_ui_name_back();
    most = rds32(args, NAMEIN_MOST);
    n = (int)rd16(w, NW_LENGTH);
    n = n > NAME_MAX_LETTERS ? NAME_MAX_LETTERS : n;
    for (i = 0; i < n; i++) {
        text[i] = rd16(w, NW_TEXT + 2u * (u32)i);
    }
    prompt_of(w, prompt, (int)sizeof prompt);
    acc_line_start(&l);
    if (first) {
        acc_part(&l, "%s", prompt);
        if (n > 0) {
            text_words(text, n, all, (int)sizeof all);
            acc_part(&l, "%s", all);
        }
        page_part(&l, page, shift);
        acc_part(&l, "%s", name_key(w, key, (int)sizeof key));
        acc_part(&l, ui_trf("up to %d letters"), most);
        typing_hint(&l);
        acc_line_say(&l, ACC_NOW);
        memcpy(g_n.asked, prompt, sizeof prompt);
    } else {
        cell = cell_now(w, &code);
        if (n == 0 && g_n.n > 0 && cell == CELL_OK) {
            /* the name was taken: the empty field is not the player's doing */
        } else if (n != g_n.n || memcmp(text, g_n.text, (size_t)n * sizeof text[0]) != 0) {
            say_change(g_n.text, g_n.n, text, n, most, 0);
        }
        turned = page != g_n.page || shift != g_n.shift;
        moved = gx != g_n.gx || gy != g_n.gy || back != g_n.back;
        if (turned && button != 0u) {
            page_part(&l, page, shift);
            if (cell < CELL_PAGE || cell > CELL_PAGE + 3u) {
                acc_part(&l, "%s", name_key(w, key, (int)sizeof key));
            }
            acc_line_say(&l, ACC_NOW);
        } else if (moved && (button & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_START | BW_KEY_X))) {
            acc_say(ACC_NOW, name_key(w, key, (int)sizeof key));
        } else if (moved && cell == CELL_OK && n >= most) {
            /* a full name sends the cursor to OK by itself */
            acc_say(ACC_QUEUE, name_key(w, key, (int)sizeof key));
        }
        /* "Please enter the name."; the question that comes back after it was said */
        if (strcmp(prompt, g_n.prompt) != 0 && strcmp(prompt, g_n.asked) != 0) {
            acc_say(ACC_NOW, prompt);
        }
    }
    g_n.gx = gx;
    g_n.gy = gy;
    g_n.page = page;
    g_n.shift = shift;
    g_n.back = back;
    g_n.n = n;
    memcpy(g_n.text, text, sizeof text);
    memcpy(g_n.prompt, prompt, sizeof prompt);
}

const AccScreen acc_screen_name_entry = { "name entry", name_match, name_poll, NULL };

/* ------------------------------------------------------------------ */
/* eidos's own keyboard                                                */
/* ------------------------------------------------------------------ */

static int kb_match(void)
{
    return eidos_pkb() != NULL;
}

static const char *kb_key(const EidosPkb *k, char *buf, int cap)
{
    char codes[128];
    const char *labels[8];
    int ids[8], parts[8], n, i;

    if (k->bar >= 0) {
        n = eidos_pkb_bar_buttons(ids, parts, labels, 8);
        for (i = 0; i < n; i++) {
            if (ids[i] == k->bar) {
                return ui_tr(labels[i]);
            }
        }
        return "";
    }
    n = eidos_pkb_keys(k->page, k->shift, codes, NULL, NULL, NULL, 128);
    return k->key >= 0 && k->key < n ? acc_front_char((u32)(unsigned char)codes[k->key], buf, cap) : "";
}

static void kb_page_part(AccLine *l, const EidosPkb *k)
{
    static const char *const page[EIDOS_PKB_PAGES] = { "UPPER", "lower", "Symbols", "qwerty" };

    acc_part(l, "%s", ui_tr(page[k->page]));
    if (k->page == EIDOS_PKB_QWERTY && k->shift) {
        acc_part(l, "%s", ui_tr(page[0]));
    }
}

static void kb_text(const EidosPkb *k, u32 *out)
{
    int i;

    for (i = 0; i < k->len; i++) {
        out[i] = (unsigned char)k->text[i];
    }
}

static void kb_poll(int entering)
{
    static EidosPkb was;
    static int wait;
    const EidosPkb *k = eidos_pkb();
    u32 now_text[EIDOS_PKB_MAX], was_text[EIDOS_PKB_MAX];
    const int hidden = k != NULL && k->secret && !k->show;
    char key[48], all[256];
    int first;
    AccLine l;

    if (k == NULL) {
        memset(&was, 0, sizeof was);        /* a password is not kept */
        return;
    }
    first = acc_front_settled(&wait, entering);
    if (wait > 0) {
        return;
    }
    kb_text(k, now_text);
    acc_line_start(&l);
    if (first) {
        acc_part(&l, "%s", k->prompt[0] != '\0' ? k->prompt : k->sub[0] != '\0' ? k->sub : k->title);
        if (k->len > 0 && hidden) {
            acc_part(&l, ui_trf("%d typed"), k->len);
        } else if (k->len > 0) {
            text_words(now_text, k->len, all, (int)sizeof all);
            acc_part(&l, "%s", all);
        }
        kb_page_part(&l, k);
        acc_part(&l, "%s", kb_key(k, key, (int)sizeof key));
        acc_part(&l, ui_trf("up to %d letters"), k->max);
        typing_hint(&l);
        acc_line_say(&l, ACC_NOW);
    } else if (k->len != was.len || strcmp(k->text, was.text) != 0) {
        kb_text(&was, was_text);
        say_change(was_text, was.len, now_text, k->len, k->max, hidden);
    } else if (k->show != was.show) {
        text_words(now_text, k->len, all, (int)sizeof all);
        acc_part(&l, "%s", ui_tr(k->show ? "Shown" : "Hidden"));
        acc_part(&l, "%s", k->show ? all : "");
        acc_line_say(&l, ACC_NOW);
    } else if (k->page != was.page || k->shift != was.shift || k->key != was.key || k->bar != was.bar) {
        if (k->page != was.page || k->shift != was.shift) {
            kb_page_part(&l, k);
        }
        acc_part(&l, "%s", kb_key(k, key, (int)sizeof key));
        acc_line_say(&l, ACC_NOW);
    } else if (k->caret != was.caret) {
        /* the letter the caret stands before */
        acc_say(ACC_NOW, k->caret >= k->len ? ui_tr("end")
                         : hidden ? ui_tr("star") : acc_front_char(now_text[k->caret], key, (int)sizeof key));
    }
    was = *k;
}

static void kb_leave(void)
{
    kb_poll(0);
}

const AccScreen acc_screen_keyboard = { "keyboard", kb_match, kb_poll, kb_leave };
