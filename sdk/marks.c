/*
 * sdk/marks.c -- the numbers of a Pokemon's marks: what they are by themselves,
 * and a line of footprints.txt over them (sdk/marks.h, docs/footprints.md).
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "marks.h"

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int listed(const u16 *k, u32 n, u32 species)
{
    while (n > 0) {
        if (k[--n] == species) {
            return 1;
        }
    }
    return 0;
}

/* The style and the number of feet of a body form. */
static void by_body(BwMarks *m, const BwMarksBody *b)
{
    /* By number: one body form holds both, and no table tells them apart. */
    static const u16 k_none[] = { 382, 489 };
    static const u16 k_drag[] = { 86, 87, 131, 363, 364, 365, 618 };
    static const u16 k_roll[] = { 74, 102 };
    int bare = BW_MARKS_NONE;       /* what it does without a footprint of its own */

    m->style = BW_MARKS_STEPS;
    m->feet = 2;
    if (listed(k_none, sizeof k_none / sizeof k_none[0], b->species)) {
        m->style = BW_MARKS_NONE;
        return;
    }
    if (listed(k_drag, sizeof k_drag / sizeof k_drag[0], b->species)) {
        m->style = BW_MARKS_DRAG;
        return;
    }
    if (listed(k_roll, sizeof k_roll / sizeof k_roll[0], b->species)) {
        m->style = BW_MARKS_ROLL;
        return;
    }
    switch (b->form) {
    case 0:  bare = BW_MARKS_ROLL; break;                       /* a head or a ball */
    case 2:  bare = BW_MARKS_HOP; break;                        /* a fish */
    case 3:  m->feet = 6; bare = BW_MARKS_STEPS; break;         /* an insect or a crab */
    case 4:  m->feet = 4; bare = BW_MARKS_STEPS; break;
    case 7:  m->feet = 6; bare = BW_MARKS_DRAG; break;          /* more than four legs, or arms that trail */
    case 6:                                                     /* several bodies */
    case 8:                                                     /* on a base */
    case 13: bare = BW_MARKS_DRAG; break;                       /* a head with arms */
    case 12: m->feet = 6; bare = BW_MARKS_SLITHER; break;       /* (a caterpillar has feet) */
    default: break;                                             /* 1, 5, 9, 10, 11: two legs */
    }
    if (!b->has_print) {
        m->style = bare;
    }
}

/* The sizes that go with a style. */
static void by_style(BwMarks *m, const BwMarksBody *b)
{
    const float wide = b->wide > 0 ? b->wide : 14.0f;
    const float deep = b->deep > 0 ? b->deep : wide;

    m->width = 2.0f * (b->foot > 0 ? b->foot : clampf(wide / 4.0f, 1.3f, 8.0f));
    m->length = m->feet > 2 ? deep * 0.55f : 0.0f;
    m->stride = 0;
    switch (m->style) {
    case BW_MARKS_SLITHER: m->size = clampf(wide * 0.2f, 2.0f, 3.5f); break;
    case BW_MARKS_DRAG:
    case BW_MARKS_ROLL:    m->size = clampf(wide * 0.4f, 2.0f, 7.0f); break;
    case BW_MARKS_HOP:     m->size = clampf(wide * 0.44f, 2.5f, 7.0f); m->stride = 16.0f; break;
    default:
        m->size = m->feet <= 2 ? clampf(m->width * 0.8f, 3.0f, 5.5f)
                : m->feet <= 4 ? clampf(m->width * 0.6f, 2.5f, 4.5f) : clampf(m->width * 0.5f, 2.0f, 3.5f);
        break;
    }
    m->wave = clampf(wide * 0.13f, 1.0f, 2.25f);
    m->wavelength = 16.0f;
}

/* One more foot of a landing: of the pair `pair` from the hindmost. */
static void place_foot(BwMarks *m, int landing, int pair, int right, int pairs)
{
    BwMarksFoot *f = &m->foot[landing][m->at[landing]++];

    f->side = right ? m->width * 0.5f : -m->width * 0.5f;
    f->ahead = pairs > 1 ? m->length * ((float)pair / (float)(pairs - 1) - 0.5f) : 0.0f;
    f->turn = right ? m->turn : -m->turn;
}

/* The pattern of a number of feet: they stand in pairs from the hindmost to the foremost, and the two feet of a pair
 * come down in turn, each pair the other way round than the one behind it.  Left first. */
static void pattern_of(BwMarks *m)
{
    const int pairs = (m->feet + 1) / 2;
    int i, any = 0;

    memset(m->at, 0, sizeof m->at);
    memset(m->foot, 0, sizeof m->foot);
    if (m->style == BW_MARKS_HOP || m->feet <= 1) {
        m->landings = 1;
        m->at[0] = 1;
        return;
    }
    /* The turns of `order`.  A turn whose feet it has not is left out, so one line can stand for two feet and for four. */
    m->landings = 0;
    for (i = 0; i < m->turns; i++) {
        int k, has = m->turn_feet[i] == 0;

        for (k = 0; k < m->turn_feet[i]; k++) {
            const int n = m->turn_foot[i][k] - 1;

            if (n < m->feet) {
                place_foot(m, m->landings, pairs - 1 - n / 2, n & 1, pairs);
                has = any = 1;
            }
        }
        m->landings += has;
    }
    if (any) {
        return;
    }
    memset(m->at, 0, sizeof m->at);
    m->landings = 2;
    for (i = 0; i < m->feet; i++) {
        const int pair = i / 2, right = i & 1;

        place_foot(m, (pair & 1) ^ right, pair, right, pairs);
    }
}

void bw_marks_default(BwMarks *m, const BwMarksBody *b)
{
    memset(m, 0, sizeof *m);
    m->cadence = 5;
    m->legs = 1;
    m->corner = 8;
    m->strength = 31;               /* as the player's own */
    m->stay = 16;
    m->fade = 16;
    m->grounds = BW_MARKS_GROUNDS;
    m->print = b->has_print ? b->species : 0;
    by_body(m, b);
    by_style(m, b);
    pattern_of(m);
    if (b->in_air) {
        m->style = BW_MARKS_NONE;
    }
}

/* ---- a line ---- */

static int fail(char *why, int size, const char *word, const char *text)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, "`%s`: %s", word, text);
    }
    return -1;
}

static int real(const char **s, float *out)
{
    char *end;
    const float v = strtof(*s, &end);

    if (end == *s || !(v > -1000.0f && v < 1000.0f)) {
        return -1;
    }
    *s = end;
    *out = v;
    return 0;
}

/* side:ahead or side:ahead:turn, `+` between the feet of a landing, `/` between landings, `-` for one without a foot */
static int pattern(BwMarks *m, const char *s)
{
    int l = 0;

    memset(m->at, 0, sizeof m->at);
    memset(m->foot, 0, sizeof m->foot);
    for (;;) {
        if (l == BW_MARKS_LANDINGS) {
            return -1;
        }
        if (*s == '-' && (s[1] == '/' || s[1] == '\0')) {
            s++;
        } else {
            for (;;) {
                BwMarksFoot *f = &m->foot[l][m->at[l]];

                if (m->at[l] == BW_MARKS_FEET || real(&s, &f->side) != 0 || *s++ != ':' || real(&s, &f->ahead) != 0) {
                    return -1;
                }
                if (*s == ':' && (s++, real(&s, &f->turn) != 0)) {
                    return -1;
                }
                m->at[l]++;
                if (*s != '+') {
                    break;
                }
                s++;
            }
        }
        l++;
        if (*s == '\0') {
            m->landings = l;
            m->own_pattern = 1;
            return 0;
        }
        if (*s++ != '/') {
            return -1;
        }
    }
}

/* The feet by their numbers, 1 the left one in front, 2 the right one in front, 3 and 4 the pair behind them: `+` between
 * those of a turn, `/` between turns, `-` for a turn without a foot.  `pairs`: as without the setting. */
static int order(BwMarks *m, const char *s)
{
    int n = 0, feet = 0;

    m->own_pattern = 0;
    m->turns = 0;
    if (strcmp(s, "pairs") == 0) {
        return 0;
    }
    memset(m->turn_feet, 0, sizeof m->turn_feet);
    for (;;) {
        if (n == BW_MARKS_LANDINGS) {
            return -1;
        }
        if (*s == '-') {
            s++;
        } else {
            for (;;) {
                char *end;
                const long foot = *s >= '1' && *s <= '9' ? strtol(s, &end, 10) : 0;
                int i;

                if (foot < 1 || foot > BW_MARKS_FEET) {
                    return -1;
                }
                for (i = 0; i < m->turn_feet[n]; i++) {
                    if (m->turn_foot[n][i] == foot) {
                        return -1;      /* (twice in one turn) */
                    }
                }
                m->turn_foot[n][m->turn_feet[n]++] = (u8)foot;
                feet++;
                s = end;
                if (*s != '+') {
                    break;
                }
                s++;
            }
        }
        n++;
        if (*s == '\0') {
            m->turns = n;
            return feet > 0 ? 0 : -1;
        }
        if (*s++ != '/') {
            return -1;
        }
    }
}

static int grounds(const char *s)
{
    static const struct { const char *name; int bit; } k[] = {
        { "sand", BW_MARKS_SAND }, { "snow", BW_MARKS_SNOW }, { "mud", BW_MARKS_MUD }, { "puddle", BW_MARKS_PUDDLE },
        { "all", BW_MARKS_GROUNDS }
    };
    int got = 0;
    size_t i;

    while (*s != '\0') {
        const size_t n = strcspn(s, ",");

        for (i = 0; i < sizeof k / sizeof k[0] && (strlen(k[i].name) != n || strncmp(s, k[i].name, n) != 0); i++) {
        }
        if (i == sizeof k / sizeof k[0]) {
            return 0;
        }
        got |= k[i].bit;
        s += n;
        s += *s == ',';
    }
    return got;
}

typedef struct Key { const char *name; float lo, hi; int whole; size_t at; } Key;
#define AT(f) offsetof(BwMarks, f)
static const Key k_keys[] = {
    { "feet", 1, 12, 1, AT(feet) },            { "cadence", 1, 120, 0, AT(cadence) },   { "stride", 0, 64, 0, AT(stride) },
    { "size", 1, 16, 0, AT(size) },            { "width", 0, 32, 0, AT(width) },        { "length", 0, 48, 0, AT(length) },
    { "turn", -180, 180, 0, AT(turn) },        { "side", -32, 32, 0, AT(side) },        { "ahead", -32, 32, 0, AT(ahead) },
    { "corner", 0, 8, 0, AT(corner) },         { "wave", 0, 8, 0, AT(wave) },             { "wavelength", 4, 64, 0, AT(wavelength) },
    { "strength", 1, 31, 1, AT(strength) },    { "stay", 0, 600, 1, AT(stay) },         { "fade", 0, 600, 1, AT(fade) },
};

static int style_word(BwMarks *m, const BwMarksBody *b, const char *w)
{
    static const struct { const char *name; int style, feet; } k[] = {
        { "none", BW_MARKS_NONE, 0 }, { "flies", BW_MARKS_NONE, 0 }, { "steps", BW_MARKS_STEPS, 0 },
        { "two_feet", BW_MARKS_STEPS, 2 }, { "four_feet", BW_MARKS_STEPS, 4 }, { "many_feet", BW_MARKS_STEPS, 6 },
        { "slither", BW_MARKS_SLITHER, 0 }, { "drag", BW_MARKS_DRAG, 0 }, { "roll", BW_MARKS_ROLL, 0 }, { "hop", BW_MARKS_HOP, 0 }
    };
    size_t i;

    if (strcmp(w, "walks") == 0) {          /* as its body does, whatever keeps it in the air */
        by_body(m, b);
        by_style(m, b);
        return 0;
    }
    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (strcmp(w, k[i].name) == 0) {
            m->style = k[i].style;
            m->feet = k[i].feet != 0 ? k[i].feet : m->feet;
            by_style(m, b);
            return 0;
        }
    }
    return -1;
}

int bw_marks_apply(BwMarks *m, const BwMarksBody *b, const char *settings, char *why, int why_size)
{
    char line[512], *w, *v;
    BwMarks to = *m;
    size_t i;
    int first = 1, unknown = 0;

    snprintf(line, sizeof line, "%s", settings);
    if ((v = strchr(line, '#')) != NULL) {
        *v = '\0';
    }
    for (w = strtok(line, " \t\r\n"); w != NULL; w = strtok(NULL, " \t\r\n"), first = 0) {
        if ((v = strchr(w, '=')) == NULL) {
            if (!first || style_word(&to, b, w) != 0) {
                return fail(why, why_size, w, "a style is none, walks, steps, two_feet, four_feet, many_feet, slither, drag, roll "
                            "or hop, and comes first");
            }
            continue;
        }
        *v++ = '\0';
        if (strcmp(w, "pattern") == 0) {
            if (pattern(&to, v) != 0) {
                return fail(why, why_size, w, "side:ahead for a foot, + between feet, / between landings, up to 16 landings of 12 feet");
            }
        } else if (strcmp(w, "order") == 0) {
            if (order(&to, v) != 0) {
                return fail(why, why_size, w, "the feet's numbers, + between those that come down together, / between turns (16 at "
                            "most), like 1/2/3/4 or 1+2/3+4; or `pairs`");
            }
        } else if (strcmp(w, "legs") == 0) {
            if (strcmp(v, "steps") != 0 && strcmp(v, "game") != 0) {
                return fail(why, why_size, w, "`steps` or `game`");
            }
            to.legs = v[0] == 's';
        } else if (strcmp(w, "ground") == 0) {
            if ((to.grounds = grounds(v)) == 0) {
                return fail(why, why_size, w, "sand, snow, mud, puddle or all, with commas");
            }
        } else if (strcmp(w, "print") == 0) {
            const size_t n = strlen(v);
            char *end;
            const unsigned long s = strtoul(v, &end, 10);

            if (strcmp(v, "oval") == 0) {
                to.print = 0;
                to.png[0] = '\0';
            } else if (*end == '\0' && end != v && s > 0 && s < 0xFFFFu) {
                to.print = (u32)s;
                to.png[0] = '\0';
            } else if (n > 4 && n < sizeof to.png && strcmp(v + n - 4, ".png") == 0 && strstr(v, "..") == NULL && v[0] != '/'
                       && strpbrk(v, "\\:") == NULL) {
                strcpy(to.png, v);
            } else {
                return fail(why, why_size, w, "a species' number, `oval` or a .png file in the mod");
            }
        } else {
            const char *s = v;
            float n = 0;

            for (i = 0; i < sizeof k_keys / sizeof k_keys[0] && strcmp(w, k_keys[i].name) != 0; i++) {
            }
            if (i == sizeof k_keys / sizeof k_keys[0]) {
                (void)fail(why, why_size, w, "this eidos has no such setting; the rest of the line counts");
                unknown = 1;
                continue;
            }
            if (real(&s, &n) != 0 || *s != '\0' || n < k_keys[i].lo || n > k_keys[i].hi || (k_keys[i].whole && n != (float)(int)n)) {
                char text[80];

                snprintf(text, sizeof text, "a %snumber from %g to %g", k_keys[i].whole ? "whole " : "", k_keys[i].lo, k_keys[i].hi);
                return fail(why, why_size, w, text);
            }
            if (k_keys[i].whole) {
                *(int *)((char *)&to + k_keys[i].at) = (int)n;
            } else {
                *(float *)((char *)&to + k_keys[i].at) = n;
            }
        }
    }
    if (first) {
        return fail(why, why_size, "=", "nothing stands after it");
    }
    if (!to.own_pattern) {
        pattern_of(&to);
    }
    *m = to;
    return unknown;
}
