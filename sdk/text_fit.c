/*
 * sdk/text_fit.c -- a mod's text line that passes its window's right edge is
 * drawn a little tighter instead of being cut.
 *
 * The game never wraps or shrinks a line: PRINTSYS_PrintStep (arm9 printsys.c)
 * draws one character, moves the pen by the character's width and goes on past
 * the bitmap's edge, where nothing is drawn.  The original text is broken by
 * hand to fit; a translation, or a line with a mod's long name in it, may not
 * be.
 *
 * Every printed string goes through that function, so it is replaced here
 * (docs/hooks.md).  Before each step it measures the rest of the line.  A line
 * that would pass the edge loses one pixel a space, or, when there are too few
 * spaces, one pixel on as many characters as it takes, spread over the line.
 * No character loses more, so text stays legible: a line that needs more than
 * that is left as it is and only logged.  That also leaves alone the text the
 * game slides through a small bitmap, which is far wider than it.
 *
 * What is never changed: a line that fits, and any line while no mod has put
 * `.msg` lines in a text archive.  A right-aligned line (BD03) that is too
 * wide starts left of the window and is not seen here.
 *
 * EIDOS_TEXT_FIT_LOG=1 logs each line that did not fit, once.
 */

#include <stdio.h>
#include <stdlib.h>

#include "text_fit.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

#define CODE_END      0xFFFFu
#define CODE_NEWLINE  0xFFFEu
#define CODE_TAG      0xF000u
#define TAG_CENTRE    0xBD02u
#define TAG_RIGHT     0xBD03u
#define TAG_MOVE      0xBD04u
#define TAG_PLACE     0xBD05u
#define GROUP_GENERAL 0xBDu
#define GROUP_PAUSE   0xBEu
#define GROUP_COLOR   0xFFu
#define LINE_HEIGHT   16
#define LETTER_GAP    1         /* a character's step ends in a blank column */

#define LOG_TAIL      8u        /* characters that tell one line from another */
#define LOG_LINES     256u

struct GfFont;
struct Bmp;

typedef void (*PrintBlitFn)(struct Bmp *bmp, s32 x, s32 y, struct GfFont *font, u16 code,
                            const u8 *glyphInfo);

/* As printsys.c declares them. */
union PrintPos {
    u32 raw;
    struct {
        s32 originX : 10;
        u32 originY : 10;
        s32 colorMode : 4;
        u32 extra : 8;
    } bits;
};

struct PrintCtx {
    s16 penX;
    s16 penY;
    union PrintPos pos;
    u16 letterSpacing;
    u16 lineSpacing;
    u16 textColor;
    u16 activeColor;
    struct GfFont *font;
    struct Bmp *bmp;
    PrintBlitFn blitGlyph;
};

extern u32  GF_FONT_GetCharWidth(struct GfFont *font, u16 ch) GAME_FN;
extern u16  BMP_GetWidth(const struct Bmp *bmp) GAME_FN;
extern u16 *PRINTSYS_ProcGeneralTag(struct PrintCtx *job, u16 *cursor) GAME_FN;
extern u16 *PRINTSYS_ProcColorTag(struct PrintCtx *job, u16 *cursor) GAME_FN;

/* The rest of a line, from a character on. */
typedef struct LineRest {
    s32 width;          /* to the last character that draws something */
    u32 characters;     /* the ones before that last one: their steps move it */
    u32 spaces;
} LineRest;

static int g_enabled;

void bw_text_fit_enable(void)
{
    g_enabled = 1;
}

static int is_space(u16 code)
{
    return code == 0x20u || code == 0x3000u;
}

static const u16 *skip_tag(const u16 *tag)
{
    return tag + 3 + tag[2];
}

static LineRest measure(const u16 *line, TextFitStep step, void *font)
{
    LineRest rest = { 0, 0, 0 };
    s32 pen = 0;
    u32 characters = 0, spaces = 0;

    while (*line != CODE_END && *line != CODE_NEWLINE) {
        if (*line == CODE_TAG) {
            if (line[1] == TAG_CENTRE || line[1] == TAG_RIGHT || line[1] == TAG_PLACE) {
                break;
            }
            if (line[1] == TAG_MOVE) {
                pen += (s16)line[3];
            }
            line = skip_tag(line);
            continue;
        }
        pen += (s32)step(font, *line);
        if (!is_space(*line)) {
            rest.width = pen - LETTER_GAP;
            rest.characters = characters;
            rest.spaces = spaces;
        } else {
            spaces++;
        }
        characters++;
        line++;
    }
    return rest;
}

u32 bw_text_fit_squeeze(const u16 *line, s32 pen, s32 width, TextFitStep step, void *font)
{
    LineRest rest = measure(line, step, font);
    s32 over = pen + rest.width - width;
    u32 every;

    if (over <= 0 || (u32)over > rest.characters) {
        return 0;
    }
    if ((u32)over <= rest.spaces) {
        return is_space(*line) ? 1u : 0u;
    }
    every = rest.characters / (u32)over;
    return rest.characters % every == every / 2u ? 1u : 0u;
}

/* ------------------------------------------------------------------ */
/* The log                                                             */
/* ------------------------------------------------------------------ */

static int log_wanted(void)
{
    static int wanted = -1;

    if (wanted < 0) {
        const char *value = getenv("EIDOS_TEXT_FIT_LOG");

        wanted = value != NULL && value[0] == '1';
    }
    return wanted;
}

/* A line is known by its last characters, which the rest of the line keeps
 * while the pen goes through it.  Returns 0 for a rest too short to tell. */
static u32 line_key(const u16 *line)
{
    u16 tail[LOG_TAIL];
    u32 count = 0, key = 2166136261u, i;

    while (*line != CODE_END && *line != CODE_NEWLINE) {
        if (*line == CODE_TAG) {
            line = skip_tag(line);
            continue;
        }
        tail[count++ % LOG_TAIL] = *line++;
    }
    if (count < LOG_TAIL) {
        return 0;
    }
    for (i = 0; i < LOG_TAIL; i++) {
        key = (key ^ tail[(count + i) % LOG_TAIL]) * 16777619u;
    }
    return key;
}

static int logged_before(u32 key)
{
    static u32 seen[LOG_LINES];
    static u32 count;
    u32 i;

    for (i = 0; i < count; i++) {
        if (seen[i] == key) {
            return 1;
        }
    }
    if (count == LOG_LINES) {
        return 1;
    }
    seen[count++] = key;
    return 0;
}

static void put_character(u16 code)
{
    if (code < 0x80u) {
        fputc((int)code, stderr);
    } else if (code < 0x800u) {
        fputc((int)(0xC0u | code >> 6), stderr);
        fputc((int)(0x80u | (code & 0x3Fu)), stderr);
    } else {
        fputc((int)(0xE0u | code >> 12), stderr);
        fputc((int)(0x80u | (code >> 6 & 0x3Fu)), stderr);
        fputc((int)(0x80u | (code & 0x3Fu)), stderr);
    }
}

static void log_line(const u16 *line, s32 pen, s32 width, TextFitStep step, void *font)
{
    LineRest rest = measure(line, step, font);
    s32 over = pen + rest.width - width;
    u32 key;

    if (over <= 0 || (key = line_key(line)) == 0u || logged_before(key)) {
        return;
    }
    fprintf(stderr, "eidos: text %d px too wide for its window of %d, %s: ", (int)over, (int)width,
            (u32)over <= rest.characters ? "drawn tighter" : "left as it is");
    while (*line != CODE_END && *line != CODE_NEWLINE) {
        if (*line == CODE_TAG) {
            line = skip_tag(line);
        } else {
            put_character(*line++);
        }
    }
    fputc('\n', stderr);
}

/* ------------------------------------------------------------------ */
/* The game's print step (arm9 printsys.c)                             */
/* ------------------------------------------------------------------ */

static u32 font_step(void *font, u16 code)
{
    return GF_FONT_GetCharWidth((struct GfFont *)font, code);
}

/* A font opened with a fixed width has no width table: the widths it gives are
 * not the pen's steps. */
static int has_widths(struct GfFont *font)
{
    return GF_FONT_GetCharWidth(font, 'M') != GF_FONT_GetCharWidth(font, 'i');
}

static u32 squeeze_at(const struct PrintCtx *job, const u16 *cursor)
{
    s32 width;

    if (!g_enabled || !has_widths(job->font)) {
        return 0;
    }
    width = (s32)BMP_GetWidth(job->bmp);
    if (log_wanted()) {
        log_line(cursor, job->penX, width, font_step, job->font);
    }
    return bw_text_fit_squeeze(cursor, job->penX, width, font_step, job->font);
}

static void print_character(struct PrintCtx *job, const u16 *cursor)
{
    u8  glyphInfo[4];
    u32 squeeze = squeeze_at(job, cursor);

    job->blitGlyph(job->bmp, job->penX, job->penY, job->font, *cursor, glyphInfo);
    job->penX = (s16)(job->penX + glyphInfo[2] - (s32)squeeze);
}

/* The game's function for the languages of the West, with print_character in
 * place of its last lines.  It runs the tags up to the next character, draws
 * that one and returns what follows it; at a pause (BE) it returns the tag,
 * unless `skipWaitTags`. */
u16 *PRINTSYS_PrintStep(struct PrintCtx *job, u16 *cursor, u32 skipWaitTags)
{
    for (;;) {
        u16 code = *cursor;

        if (code == CODE_END) {
            return cursor;
        }
        if (code == CODE_NEWLINE) {
            job->penX = (s16)job->pos.bits.originX;
            job->penY = (s16)(job->penY + LINE_HEIGHT);
            cursor++;
            continue;
        }
        if (code != CODE_TAG) {
            print_character(job, cursor);
            return cursor + 1;
        }
        switch (cursor[1] >> 8) {
        case GROUP_GENERAL:
            cursor = PRINTSYS_ProcGeneralTag(job, cursor);
            break;
        case GROUP_COLOR:
            cursor = PRINTSYS_ProcColorTag(job, cursor);
            break;
        case GROUP_PAUSE:
            if (skipWaitTags == 0) {
                return cursor;
            }
            cursor += 3 + cursor[2];
            break;
        default:
            cursor += 3 + cursor[2];
            break;
        }
    }
}
