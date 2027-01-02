/*
 * sdk/starter_caption.c -- see starter_caption.h.  Used by the DS screens
 * (stubs/ov/patch_ov223_psel.c), the one-screen interface and the screen
 * reader (engine/ui/recipe_starter.c).
 */
#include "starter_caption.h"

#include <stddef.h>
#include <string.h>

/* The game's functions are weak: the library also links without the game. */
#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

struct PersonalData;

extern struct MsgBank *MSGDATA_CreateFromArchive(u32 resident, u32 arcId, u16 fileId, u32 heapId) GAME_FN;
extern u32 MSGDATA_Delete(struct MsgBank *bank) GAME_FN;
extern struct Strbuf *MSGDATA_AllocString(struct MsgBank *bank, u32 index) GAME_FN;
extern u16 MSGDATA_GetMessageCount(const struct MsgBank *bank) GAME_FN;
extern struct Strbuf *STRBUF_Create(u32 capacity, u32 heapId) GAME_FN;
extern void STRBUF_Delete(struct Strbuf *strbuf) GAME_FN;
extern void STRBUF_SetString(struct Strbuf *strbuf, const u16 *srcChars) GAME_FN;
extern void STRBUF_ToChars(struct Strbuf *strbuf, u16 *out, u32 maxChars) GAME_FN;
extern struct PersonalData *POKE_PERSONAL_Create(u32 species, int form, u32 heap) GAME_FN;
extern void POKE_PERSONAL_Delete(struct PersonalData *data) GAME_FN;
extern u32 POKE_PERSONAL_GetParam(const struct PersonalData *data, u32 field) GAME_FN;

#define TEXT_END        0xFFFFu
#define ARC_TEXT        2u      /* a/0/0/2: the game's words      */
#define BANK_TYPES      199u    /* the types' names, line = type  */
#define PERSONAL_TYPE1  6u

#define TEXT_CAP        128u
#define WORD_CAP        32u

/* The captions' lines and the type each one names. */
static const struct {
    u8 line, type;
} k_line[3] = {
    { 16, 10 },                 /* Water */
    { 17, 9 },                  /* Fire  */
    { 18, 11 },                 /* Grass */
};

/* The types whose name in the list is not the word the game's sentences use:
 * German joins Grass with an n ("Pflanzen-Pokemon"), and the Italian list
 * cuts Bug short ("Coleott."; the sentences say "di tipo Coleottero"). */
static const struct {
    u16 name[12], word[12];
} k_word[2] = {
    { { 'P', 'f', 'l', 'a', 'n', 'z', 'e', TEXT_END },
      { 'P', 'f', 'l', 'a', 'n', 'z', 'e', 'n', TEXT_END } },
    { { 'C', 'o', 'l', 'e', 'o', 't', 't', '.', TEXT_END },
      { 'C', 'o', 'l', 'e', 'o', 't', 't', 'e', 'r', 'o', TEXT_END } },
};

static u32 text_len(const u16 *s)
{
    u32 n = 0;

    while (s[n] != TEXT_END) {
        n++;
    }
    return n;
}

static int text_same(const u16 *a, const u16 *b)
{
    u32 n = text_len(a);

    return n == text_len(b) && memcmp(a, b, n * sizeof *a) == 0;
}

static const u16 *sentence_word(const u16 *name)
{
    u32 i;

    for (i = 0; i < 2; i++) {
        if (text_same(name, k_word[i].name)) {
            return k_word[i].word;
        }
    }
    return name;
}

int bw_starter_swap_type(u16 *text, u32 cap, const u16 *was, const u16 *now)
{
    u32 len, a, b, at;

    was = sentence_word(was);
    now = sentence_word(now);
    len = text_len(text);
    a = text_len(was);
    b = text_len(now);
    if (a == 0 || b == 0 || a > len || len - a + b + 1 > cap) {
        return 0;
    }
    for (at = 0; at + a <= len; at++) {
        if (memcmp(text + at, was, a * sizeof *text) == 0) {
            memmove(text + at + b, text + at + a, (len + 1 - at - a) * sizeof *text);
            memcpy(text + at, now, b * sizeof *text);
            return 1;
        }
    }
    return 0;
}

static u32 first_type(u32 species, u32 heap)
{
    struct PersonalData *data = POKE_PERSONAL_Create(species, 0, heap);
    u32 type = POKE_PERSONAL_GetParam(data, PERSONAL_TYPE1);

    POKE_PERSONAL_Delete(data);
    return type;
}

static void read_line(struct MsgBank *bank, u32 line, u16 *out, u32 cap)
{
    struct Strbuf *s = MSGDATA_AllocString(bank, line);
    u32 i;

    for (i = 0; i < cap; i++) {
        out[i] = TEXT_END;
    }
    STRBUF_ToChars(s, out, cap - 1);
    STRBUF_Delete(s);
}

struct Strbuf *bw_starter_caption(struct MsgBank *bank, u32 line, u32 species, u32 heap)
{
    u16 text[TEXT_CAP], was[WORD_CAP], now[WORD_CAP];
    struct MsgBank *types;
    struct Strbuf *changed;
    u32 i, type;

    for (i = 0; i < 3 && k_line[i].line != line; i++) {
    }
    if (i == 3) {
        return MSGDATA_AllocString(bank, line);
    }
    type = first_type(species, heap);
    if (type == k_line[i].type) {
        return MSGDATA_AllocString(bank, line);
    }
    was[0] = now[0] = TEXT_END;
    types = MSGDATA_CreateFromArchive(0, ARC_TEXT, BANK_TYPES, heap);
    if (type < MSGDATA_GetMessageCount(types)) {
        read_line(types, k_line[i].type, was, WORD_CAP);
        read_line(types, type, now, WORD_CAP);
    }
    MSGDATA_Delete(types);
    read_line(bank, line, text, TEXT_CAP);
    if (!bw_starter_swap_type(text, TEXT_CAP, was, now)) {
        return MSGDATA_AllocString(bank, line);
    }
    changed = STRBUF_Create(TEXT_CAP, heap);
    STRBUF_SetString(changed, text);
    return changed;
}
