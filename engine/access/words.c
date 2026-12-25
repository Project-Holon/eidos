/*
 * engine/access/words.c -- the words more than one reader says (access.h):
 * lines built from pieces, places in a list, genders, conditions, moves.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "game_text.h"
#include "ui_lang.h"

extern u32 bw_dex_form_record(u32 species, u32 form) __attribute__((weak));     /* sdk/dex_data.c */

void acc_line_start(AccLine *l)
{
    l->n = 0;
    l->each = 0;
    l->s[0] = '\0';
}

void acc_part(AccLine *l, const char *fmt, ...)
{
    char piece[512];
    const char *join = "";
    va_list ap;
    int n;

    va_start(ap, fmt);
    vsnprintf(piece, sizeof piece, fmt, ap);
    va_end(ap);
    if (piece[0] == '\0') {
        return;
    }
    if (l->each) {
        acc_lines_text(piece);
        return;
    }
    if (l->n > 0) {
        /* no comma after a sentence ("... by 20 points. 2 of 7") */
        join = strchr(".?!:", l->s[l->n - 1]) != NULL ? " " : ", ";
    }
    n = snprintf(l->s + l->n, sizeof l->s - (size_t)l->n, "%s%s", join, piece);
    if (n > 0) {
        l->n += n;
        if (l->n > (int)sizeof l->s - 1) {
            l->n = (int)sizeof l->s - 1;
        }
    }
}

void acc_line_say(const AccLine *l, unsigned how)
{
    acc_say(how, l->s);
}

char *acc_clean(const char *text, char *out, int cap)
{
    int at = 0;
    const char *p = text;

    while (*p != '\0' && at + 1 < cap) {
        char c = *p++;

        if ((unsigned char)c == 0xE2u && (unsigned char)p[0] == 0x92u
            && ((unsigned char)p[1] == 0x86u || (unsigned char)p[1] == 0x87u)) {
            /* the game's two PKMN letters, which no voice reads */
            const char *w = (unsigned char)p[1] == 0x86u ? "Pok\xC3\xA9" : "mon";

            while (*w != '\0' && at + 1 < cap) {
                out[at++] = *w++;
            }
            p += 2;
            continue;
        }
        if ((unsigned char)c == 0xE2u && (unsigned char)p[0] == 0x91u
            && ((unsigned char)p[1] == 0xADu || (unsigned char)p[1] == 0xAEu)) {
            /* the game's male and female signs (0x246D, 0x246E), a word of their own */
            const char *w = acc_gender((unsigned char)p[1] == 0xADu ? 0 : 1);

            if (at > 0 && out[at - 1] != ' ' && at + 1 < cap) {
                out[at++] = ' ';
            }
            while (*w != '\0' && at + 1 < cap) {
                out[at++] = *w++;
            }
            p += 2;
            continue;
        }
        if (c == '\n' || c == '\r' || c == '\t') {
            c = ' ';
        }
        if (c == ' ') {
            /* "crea- tures": the game cut the word at the end of a line */
            if (at >= 2 && out[at - 1] == '-' && ((unsigned char)out[at - 2] | 0x20) >= 'a'
                && ((unsigned char)out[at - 2] | 0x20) <= 'z' && p[-1] == '\n' && *p >= 'a' && *p <= 'z') {
                at--;
                continue;
            }
            if (at == 0 || out[at - 1] == ' ') {
                continue;
            }
        }
        out[at++] = c;
    }
    while (at > 0 && out[at - 1] == ' ') {
        at--;
    }
    /* never end inside a character */
    if (*p != '\0') {
        while (at > 0 && ((unsigned char)out[at - 1] & 0xC0u) == 0x80u) {
            at--;
        }
        if (at > 0 && (unsigned char)out[at - 1] >= 0xC0u) {
            at--;
        }
    }
    out[at] = '\0';
    return out;
}

void acc_position(AccLine *l, int at, int of)
{
    if (at > 0 && of > 0 && !l->each) {
        acc_part(l, ui_trf("%d of %d"), at, of);
    }
}

/* Letters without case: a Pokemon from an older game has its name in capitals. */
static int same_word(const char *a, const char *b)
{
    while (*a != '\0' && (*a == *b || ((*a | 0x20) == (*b | 0x20) && (*a | 0x20) >= 'a' && (*a | 0x20) <= 'z'))) {
        a++;
        b++;
    }
    return *a == *b;
}

void acc_kind(AccLine *l, const char *name, int species, int form)
{
    const char *kind = ui_game_line(2, 70, (u32)species), *look;
    char letter[2] = { (char)('A' + form), '\0' };

    if (species <= 0 || kind == NULL) {
        return;
    }
    if (!same_word(name, kind)) {
        acc_part(l, "%s", kind);
    }
    if (species == 201) {               /* Unown: the bank has "One form" for all of them */
        acc_part(l, "%s", form < 26 ? letter : ui_tr(form == 26 ? "exclamation mark" : "question mark"));
        return;
    }
    look = bw_dex_form_record != NULL ? ui_game_line(2, 244, bw_dex_form_record((u32)species, (u32)form)) : NULL;
    /* most have a space there; Rotom and Arceus their own name */
    if (look != NULL && strcmp(look, " ") != 0 && !same_word(look, kind)) {
        acc_part(l, "%s", look);
    }
}

const char *acc_gender(int gender)
{
    return gender == 0 ? ui_tr("male") : gender == 1 ? ui_tr("female") : "";
}

const char *acc_condition(int cond)
{
    static const char *const k[ACC_CONDITIONS] = {
        "", "paralyzed", "asleep", "frozen", "burned", "poisoned", "badly poisoned", "fainted"
    };

    return cond > 0 && cond < ACC_CONDITIONS ? ui_tr(k[cond]) : "";
}

void acc_move_strength(AccLine *l, int klass, int power, int accuracy)
{
    static const char *const k_class[3] = { "status", "physical", "special" };

    if (klass >= 0 && klass < 3) {
        acc_part(l, "%s", ui_tr(k_class[klass]));
    }
    if (power > 1) {
        acc_part(l, ui_trf("power %d"), power);
    }
    if (accuracy > 0 && accuracy <= 100) {
        acc_part(l, ui_trf("accuracy %d"), accuracy);
    }
}

/* "HP" and "PP" in the game's languages: read as letters. */
static int is_short(const char *w, int n)
{
    static const char k[] = "HP PP PV PS KP AP";
    int i;

    for (i = 0; n == 2 && k[i] != '\0'; i += k[i + 2] != '\0' ? 3 : 2) {
        if (w[0] == k[i] && w[1] == k[i + 1]) {
            return 1;
        }
    }
    return 0;
}

const char *acc_word(const char *label, char *out, int cap)
{
    int i = 0;

    snprintf(out, (size_t)cap, "%s", label);
    while (out[i] != '\0') {
        int from = i, letters = 0, j;

        while (((unsigned char)out[i] | 0x20) >= 'a' && ((unsigned char)out[i] | 0x20) <= 'z' ? 1 : (unsigned char)out[i] >= 0x80) {
            if (out[i] >= 'a' && out[i] <= 'z') {
                letters = -100;         /* already in small letters */
            }
            letters += ((unsigned char)out[i] & 0xC0u) != 0x80u;
            i++;
        }
        for (j = from + 1; letters >= 2 && !is_short(out + from, i - from) && j < i; j++) {
            if (out[j] >= 'A' && out[j] <= 'Z') {
                out[j] = (char)(out[j] | 0x20);
            } else if ((unsigned char)out[j - 1] == 0xC3u && (unsigned char)out[j] >= 0x80u && (unsigned char)out[j] <= 0x9Eu
                       && (unsigned char)out[j] != 0x97u && j - 1 > from) {
                out[j] = (char)((unsigned char)out[j] | 0x20u);         /* Latin-1's capitals */
            }
        }
        if (i == from) {
            i++;
        }
    }
    return out;
}
