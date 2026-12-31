/*
 * engine/ui/game_text.c -- the game's text as UTF-8 (game_text.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "kit.h"
#include "port.h"
#include "ui.h"

#define CH_END      0xFFFFu
#define CH_LINE     0xFFFEu
#define CH_PAGE     0xE000u
#define CH_TAG      0xF000u
#define CH_PACKED   0xF100u     /* a name of nine-bit characters follows      */

/* a string buffer: u16 capacity, u16 length, u32 magic, the characters */
#define SB_LENGTH   0x02u
#define SB_MAGIC    0x04u
#define SB_CHARS    0x08u
#define SB_LIVE     0xB6F8D2ECu /* cleared when the game deletes it           */

/* the two pauses that wait for a button and go on in an emptied window (printsys.c, the 0xBE tags) */
#define TAG_SCROLL  0xBE00u
#define TAG_CLEAR   0xBE01u
#define TAG_GAP     0xBD04u     /* so many dots free                          */

#define TEXT_MAX    1024        /* characters of one string that are read     */

extern s32 MSGDATA_GetLanguageIndex(const void *file) __attribute__((weak));
extern void MSGDATA_ReadString(void *bank, u32 index, void *dest) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Characters                                                          */
/* ------------------------------------------------------------------ */

int ui_utf8_put(char *out, int at, int cap, u32 c)
{
    if (c < 0x80u) {
        if (at + 1 < cap) {
            out[at++] = (char)c;
        }
    } else if (c < 0x800u) {
        if (at + 2 < cap) {
            out[at++] = (char)(0xC0u | (c >> 6));
            out[at++] = (char)(0x80u | (c & 0x3Fu));
        }
    } else if (at + 3 < cap) {
        out[at++] = (char)(0xE0u | (c >> 12));
        out[at++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
        out[at++] = (char)(0x80u | (c & 0x3Fu));
    }
    return at;
}

#define TAG_MONTH   0x0180u     /* a month's name (WORDSET_SetSlotMonth); a slot may hold its number */
#define MONTHS_BANK 278         /* the months' names */

/* The word a tag stands for, or NULL.  The kinds 0x01xx are words, 0x02xx
 * numbers; their first argument is the word set's slot (WORDSET_CopyTaggedText). */
static const char *tag_word(const UiTextTags *t, u32 kind, u32 argc, u32 arg0)
{
    const u32 group = kind & 0xFF00u;

    if (t == NULL) {
        return NULL;
    }
    if (kind == TAG_MONTH && argc >= 1u && arg0 < (u32)t->nslots && t->slots[arg0] != NULL) {
        /* (French, German and Italian dates have the month by name) */
        const int month = atoi(t->slots[arg0]);

        if (month >= 1 && month <= 12) {
            return ui_game_line(2, MONTHS_BANK, (u32)month - 1u);
        }
    }
    if ((group == 0x0100u || group == 0x0200u) && argc >= 1u && arg0 < (u32)t->nslots && t->slots[arg0] != NULL) {
        return t->slots[arg0];
    }
    if (kind == 0x0100u && t->name != NULL) {
        return t->name;
    }
    if (kind == 0x0102u && t->pokemon != NULL) {
        return t->pokemon;
    }
    if (kind == 0x0109u && t->item != NULL) {
        return t->item;
    }
    return t->any;
}

/* A packed name (wordset.c, the nine-bit unpacker): the low bits first,
 * 0x1FF ends it. */
static int unpack(const u16 *u, int n, u16 *out, int max)
{
    u32 bits = 0, have = 0;
    int i, len = 0;

    for (i = 1; i < n; i++) {
        bits |= (u32)u[i] << have;
        have += 16;
        while (have >= 9 && len < max) {
            const u32 code = bits & 0x1FFu;

            bits >>= 9;
            have -= 9;
            if (code == 0x1FFu) {
                return len;
            }
            out[len++] = (u16)code;
        }
    }
    return len;
}

int ui_utf8_tags(const u16 *u, int n, char *out, int cap, unsigned flags, const UiTextTags *tags)
{
    u16 name[128];
    int i, at = 0;

    if (n > 0 && u[0] == CH_PACKED) {
        n = unpack(u, n, name, 128);
        u = name;
    }
    for (i = 0; i < n && u[i] != CH_END && u[i] != 0; i++) {
        u32 c = u[i];

        if (c == CH_TAG) {
            const char *word;

            if (i + 2 >= n || u[i + 1] == CH_END) {
                break;
            }
            if ((flags & UI_TEXT_LAST_PAGE) != 0 && (u[i + 1] == TAG_SCROLL || u[i + 1] == TAG_CLEAR)) {
                at = 0;
            }
            word = tag_word(tags, u[i + 1], u[i + 2], i + 3 < n ? u[i + 3] : 0);
            while (word != NULL && *word != '\0' && at + 1 < cap) {
                out[at++] = *word++;
            }
            i += 2 + (int)u[i + 2];
            continue;
        }
        if (c == CH_LINE || c == 0x000Au) {
            c = (flags & UI_TEXT_LINES) != 0 ? '\n' : ' ';
            if (c == ' ' && at > 0 && out[at - 1] == ' ') {
                continue;                       /* the line ended in a space already */
            }
        } else if (c == CH_PAGE) {
            c = ' ';
        } else if (c < 0x20u || (c >= 0xD800u && c <= 0xF8FFu)) {
            continue;                           /* not a letter          */
        }
        at = ui_utf8_put(out, at, cap, c);
    }
    out[at] = '\0';
    return at;
}

int ui_utf8(const u16 *u, int n, char *out, int cap, unsigned flags)
{
    return ui_utf8_tags(u, n, out, cap, flags, NULL);
}

int ui_strbuf_utf8(const void *strbuf, char *out, int cap, unsigned flags)
{
    out[0] = '\0';
    if (strbuf == NULL || rd32(strbuf, SB_MAGIC) != SB_LIVE) {
        return 0;
    }
    return ui_utf8((const u16 *)((const u8 *)strbuf + SB_CHARS), (int)rd16(strbuf, SB_LENGTH), out, cap, flags);
}

/* struct TextPrinter (arm9/printsys.c): the character that is printed next. */
#define TP_CURSOR   0x14u

int ui_strbuf_page(const void *strbuf, const void *printer, char *out, int cap, unsigned flags)
{
    const u16 *text, *at;
    int i, n, first = 0, end = 0, next = 0, k;

    out[0] = '\0';
    if (strbuf == NULL || rd32(strbuf, SB_MAGIC) != SB_LIVE) {
        return 0;
    }
    text = (const u16 *)((const u8 *)strbuf + SB_CHARS);
    n = (int)rd16(strbuf, SB_LENGTH);
    at = printer != NULL ? (const u16 *)rdp(printer, TP_CURSOR) : NULL;
    if (at < text || at > text + n) {
        at = text + n;                          /* it is done, its work is another's now */
    }
    for (i = 0; i < n && text[i] != CH_END; i = k) {
        k = i + 1;
        if (text[i] == CH_TAG && i + 2 < n) {
            k = i + 3 + (int)text[i + 2];
            if (text[i + 1] == TAG_SCROLL || text[i + 1] == TAG_CLEAR) {
                if (k < n && text[k] == CH_LINE) {
                    k++;        /* (the printer leaves out a line break after a wait) */
                }
                if (end > next && at <= text + k) {
                    break;      /* it waits here, the cursor behind the tag */
                }
                next = k;
                continue;
            }
        }
        if (first != next) {
            first = next;       /* (a pause with nothing after it starts no page) */
        }
        end = k;
    }
    return ui_utf8(text + first, end - first, out, cap, flags);
}

int ui_strbuf_pieces(const void *strbuf, UiTextPiece *out, int max)
{
    const u16 *u;
    int n, i, from = 0, line = 0, gap = 0, count = 0;

    if (strbuf == NULL || rd32(strbuf, SB_MAGIC) != SB_LIVE) {
        return 0;
    }
    u = (const u16 *)((const u8 *)strbuf + SB_CHARS);
    n = (int)rd16(strbuf, SB_LENGTH);
    for (i = 0; i <= n && count < max; i++) {
        const int end = i == n || u[i] == CH_END, tag = !end && u[i] == CH_TAG && i + 2 < n;

        if (end || u[i] == CH_LINE || (tag && u[i + 1] == TAG_GAP)) {
            if (i > from) {
                out[count].line = line;
                out[count].gap = gap;
                gap = 0;
                (void)ui_utf8(u + from, i - from, out[count].s, (int)sizeof out[count].s, 0);
                count++;
            }
            if (end) {
                break;
            }
            if (tag) {
                gap += u[i + 2] > 0 && i + 3 < n ? (int)u[i + 3] : 0;
                i += 2 + (int)u[i + 2];
            } else {
                gap = 0;
                line++;
            }
            from = i + 1;
        } else if (tag) {
            i += 2 + (int)u[i + 2];
        }
    }
    return count;
}

int ui_open_bank_text(void *bank, u32 index, char *out, int cap, unsigned flags)
{
    struct {
        u16 capacity, length;
        u32 magic;
        u16 chars[512];
    } sb = { 512, 0, SB_LIVE, { CH_END } };

    out[0] = '\0';
    if (bank == NULL || MSGDATA_ReadString == NULL) {
        return 0;
    }
    MSGDATA_ReadString(bank, index, &sb);
    return ui_utf8(sb.chars, 512, out, cap, flags);
}

/* ------------------------------------------------------------------ */
/* The message banks                                                   */
/* ------------------------------------------------------------------ */

typedef struct Bank {
    int arc, member;
    u8 *data;                   /* NULL: the bank cannot be read */
    u32 size;
    u32 count;                  /* its strings */
    s32 lang;                   /* the language `kept` is in */
    char **kept;                /* two a string, made when first asked for: on one line, with its line breaks */
} Bank;
static Bank *g_bank;            /* every bank asked for */
static int g_nbank, g_cap_bank;

static void forget_texts(Bank *b)
{
    u32 i;

    for (i = 0; b->kept != NULL && i < 2u * b->count; i++) {
        free(b->kept[i]);
        b->kept[i] = NULL;
    }
}

static void forget_banks(void)
{
    int i;

    for (i = 0; i < g_nbank; i++) {
        forget_texts(&g_bank[i]);
        free(g_bank[i].kept);
        free(g_bank[i].data);
    }
    g_nbank = 0;
}

static Bank *bank_get(int arc, int member)
{
    static u32 gen;
    char path[16];
    BwArcFile f;
    Bank *b;
    long n;
    int i;

    if (gen != eidos_ui_data_generation()) {
        gen = eidos_ui_data_generation();       /* another game's data: its own text */
        forget_banks();
    }
    for (i = 0; i < g_nbank; i++) {
        if (g_bank[i].arc == arc && g_bank[i].member == member) {
            return g_bank[i].data != NULL ? &g_bank[i] : NULL;
        }
    }
    if (g_nbank == g_cap_bank) {
        const int cap = g_cap_bank != 0 ? g_cap_bank * 2 : 32;

        b = (Bank *)realloc(g_bank, (size_t)cap * sizeof *b);
        if (b == NULL) {
            return NULL;
        }
        g_bank = b;
        g_cap_bank = cap;
    }
    b = &g_bank[g_nbank++];
    memset(b, 0, sizeof *b);
    b->arc = arc;
    b->member = member;
    snprintf(path, sizeof path, "a/0/0/%d", arc);
    if (member < 0 || bw_arc_open(&f, path) != 0) {
        return NULL;
    }
    n = (u32)member < f.count ? bw_arc_member_size(&f, (u32)member) : 0;
    if (n > 16) {
        b->data = (u8 *)malloc((size_t)n);
        if (b->data != NULL && bw_arc_read_member(&f, (u32)member, b->data, (u32)n) == n) {
            b->size = (u32)n;
            b->count = le16(b->data + 2);
        } else {
            free(b->data);
            b->data = NULL;
        }
    }
    bw_arc_close(&f);
    return b->data != NULL ? b : NULL;
}

static u32 bank_lang(const Bank *b)
{
    const u32 langs = le16(b->data);
    const s32 l = langs > 1 && MSGDATA_GetLanguageIndex != NULL ? MSGDATA_GetLanguageIndex(b->data) : 0;

    return l > 0 && (u32)l < langs ? (u32)l : 0;
}

/* A bank: u16 languages, u16 count, u32 size, u32 reserved, then a section
 * offset per language.  A section: u32 size, then 8 bytes a string (u32
 * offset, u16 length, u16 reserved).  The characters are enciphered with a
 * key of the string's index, turned 3 bits a character (arm9/msgdata.c).
 * Returns the string's length, -1 when it is not there. */
static int bank_units(const Bank *b, u32 index, u16 *units, int max)
{
    u32 section, start, len, i;
    const u8 *entry;
    u16 key;

    if (b == NULL || index >= b->count || 16u + 4u * bank_lang(b) > b->size) {
        return -1;
    }
    section = le32(b->data + 12 + 4 * bank_lang(b));
    if ((u64)section + 4u + 8ull * (index + 1u) > b->size) {
        return -1;
    }
    entry = b->data + section + 4 + 8 * index;
    start = le32(entry);
    len = le16(entry + 4);
    if ((u64)section + start + 2ull * len > b->size) {
        return -1;
    }
    if (len > (u32)max) {
        len = (u32)max;
    }
    key = (u16)((index + 3u) * 0x2983u);
    for (i = 0; i < len; i++) {
        units[i] = (u16)(le16(b->data + section + start + 2 * i) ^ key);
        key = (u16)((key << 3) | (key >> 13));
    }
    return (int)len;
}

/* The pages name a text by Black's numbers.  The program of another game
 * has this function (games/), which gives the place of the same text there;
 * 0: that game has no such text. */
extern int ui_text_place(int *arc, int *member, u32 *index) __attribute__((weak));

static int text_place(int *arc, int *member, u32 *index)
{
    return ui_text_place == NULL || ui_text_place(arc, member, index);
}

static int text_at(int arc, int member, u32 index, char *out, int cap, unsigned flags, const UiTextTags *tags)
{
    u16 units[TEXT_MAX];
    const int n = bank_units(bank_get(arc, member), index, units, TEXT_MAX);

    out[0] = '\0';
    return n > 0 ? ui_utf8_tags(units, n, out, cap, flags, tags) : 0;
}

int ui_bank_text(int arc, int member, u32 index, char *out, int cap, unsigned flags, const UiTextTags *tags)
{
    out[0] = '\0';
    return text_place(&arc, &member, &index) ? text_at(arc, member, index, out, cap, flags, tags) : 0;
}

static const char *kept_text(int arc, int member, u32 index, unsigned flags)
{
    Bank *b;
    char text[3 * TEXT_MAX + 1], **at;
    int n;

    if (!text_place(&arc, &member, &index) || (b = bank_get(arc, member)) == NULL || index >= b->count) {
        return "";
    }
    if (b->lang != (s32)bank_lang(b)) {
        b->lang = (s32)bank_lang(b);
        forget_texts(b);
    }
    if (b->kept == NULL && (b->kept = (char **)calloc(2u * b->count, sizeof *b->kept)) == NULL) {
        return "";
    }
    at = &b->kept[2u * index + ((flags & UI_TEXT_LINES) != 0 ? 1u : 0u)];
    if (*at == NULL) {
        n = text_at(arc, member, index, text, (int)sizeof text, flags, NULL);
        *at = (char *)malloc((size_t)n + 1u);
        if (*at == NULL) {
            return "";
        }
        memcpy(*at, text, (size_t)n + 1u);
    }
    return *at;
}

const char *ui_game_text(int arc, int member, u32 index)
{
    return kept_text(arc, member, index, UI_TEXT_LINES);
}

const char *ui_game_line(int arc, int member, u32 index)
{
    return kept_text(arc, member, index, 0);
}

void ui_game_text_fill(int arc, int member, u32 index, const char *const *slots, int nslots, char *out, int max)
{
    const UiTextTags tags = { .slots = slots, .nslots = nslots };

    (void)ui_bank_text(arc, member, index, out, max, UI_TEXT_LINES, &tags);
}

/* A TM's or HM's move, 0 for any other item. */
extern u16 FILE_UTIL_GetMachineMove(u16 item) __attribute__((weak));

const char *ui_item_full_name(u32 id, char *out, int cap)
{
    const int move = FILE_UTIL_GetMachineMove != NULL && id != 0 ? (int)FILE_UTIL_GetMachineMove((u16)id) : 0;

    if (move == 0) {
        snprintf(out, (size_t)cap, "%s", ui_item_name(id));
    } else {
        const char *game = ui_game_text(2, 203, (u32)move);
        const char *modern = ui_move_name_modern(move, game);

        snprintf(out, (size_t)cap, "%s %s", ui_item_name(id), modern != NULL ? modern : game);
    }
    return out;
}
