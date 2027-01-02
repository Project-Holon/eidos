/*
 * sdk/discord_status.c -- the words of the player's status in Discord
 * (sdk/discord_status.h).
 */

#include "discord_status.h"

#include <stdio.h>
#include <string.h>

/* The letters the game's text has in code points of its own use. */
#define CH_PK 0x2486u
#define CH_MN 0x2487u
#define CH_MALE 0x246Du
#define CH_FEMALE 0x246Eu

/* The character at `*s`, moving past it; 0 at the end or at broken text. */
static u32 next_char(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    u32 c = p[0], n = c < 0x80u ? 0u : (c & 0xE0u) == 0xC0u ? 1u : (c & 0xF0u) == 0xE0u ? 2u : 3u, i;

    if (n != 0u) {
        c &= 0x3Fu >> n;
    }
    for (i = 1; i <= n; i++) {
        if ((p[i] & 0xC0u) != 0x80u) {
            return 0;
        }
        c = c << 6 | (p[i] & 0x3Fu);
    }
    *s += c != 0u ? n + 1u : 0u;
    return c;
}

void bw_discord_line_add(char *line, u32 size, const char *part)
{
    const size_t have = strlen(line), n = strlen(part), sep = have != 0u ? 2u : 0u;

    if (n == 0u || have + sep + n >= size) {
        return;
    }
    memcpy(line + have, ", ", sep);
    memcpy(line + have + sep, part, n + 1u);
}

void bw_discord_line_clean(char *line)
{
    const char *s = line;
    char *out = line;           /* never past `s`: nothing below gets longer */
    u32 c;

    for (;;) {
        const char *at = s;
        const char *as = NULL;

        c = next_char(&s);
        if (c == 0u) {
            break;
        }
        if (c <= ' ' || c == 0x7Fu || c == 0x3000u) {
            if (out == line || out[-1] == ' ') {
                continue;
            }
            as = " ";
        } else if (c == CH_PK) {
            as = "PK";
        } else if (c == CH_MN) {
            as = "MN";
        } else if (c == CH_MALE) {
            as = "\xE2\x99\x82";
        } else if (c == CH_FEMALE) {
            as = "\xE2\x99\x80";
        } else if ((c >= 0xE000u && c < 0xF900u) || (c >= 0xFFF0u && c < 0x10000u)) {
            continue;
        }
        if (as != NULL) {
            memcpy(out, as, strlen(as));
            out += strlen(as);
        } else {
            memmove(out, at, (size_t)(s - at));
            out += s - at;
        }
    }
    if (out != line && out[-1] == ' ') {
        out--;
    }
    *out = '\0';
}

typedef struct Out {
    char *p;
    u32 n, size;
} Out;

static void put(Out *o, const char *s)
{
    const u32 n = (u32)strlen(s);

    if (o->n + n < o->size) {
        memcpy(o->p + o->n, s, n + 1u);
    }
    o->n += n;
}

/* ,"key":"text" -- left out when Discord would refuse it (one character). */
static void put_text(Out *o, const char *key, const char *text)
{
    const char *s = text;

    if (next_char(&s) == 0u || next_char(&s) == 0u) {
        return;
    }
    put(o, ",\"");
    put(o, key);
    put(o, "\":\"");
    for (s = text; *s != '\0'; s++) {
        char c[3] = { *s, '\0', '\0' };

        if (*s == '"' || *s == '\\') {
            c[0] = '\\';
            c[1] = *s;
        }
        put(o, c);
    }
    put(o, "\"");
}

u32 bw_discord_status_json(const BwDiscordStatus *s, long long start, char *out, u32 size)
{
    const int white = s->game == 'W';
    const char *title = white ? "Pok\xC3\xA9mon White" : "Pok\xC3\xA9mon Black";
    Out o = { out, 0, size };
    char num[48];

    put(&o, "{\"type\":0");
    put_text(&o, "name", title);
    put_text(&o, "details", s->doing);
    put_text(&o, "state", s->more);
    snprintf(num, sizeof num, ",\"timestamps\":{\"start\":%lld}", start);
    put(&o, num);
    put(&o, ",\"assets\":{\"large_image\":");
    put(&o, white ? "\"white\"" : "\"black\"");
    put_text(&o, "large_text", title);
    if (s->player != 0) {
        put_text(&o, "small_image", s->player == 'F' ? "hilda" : "hilbert");
        put_text(&o, "small_text", s->look);
    }
    put(&o, "}}");
    return o.n < size ? o.n : 0u;
}

static int same(const BwDiscordStatus *a, const BwDiscordStatus *b)
{
    return a->game == b->game && a->player == b->player && strcmp(a->look, b->look) == 0
        && strcmp(a->doing, b->doing) == 0 && strcmp(a->more, b->more) == 0;
}

int bw_discord_hold(BwDiscordHold *h, const BwDiscordStatus *now, const BwDiscordStatus *unknown, u64 ms)
{
    if (now != NULL || !h->known_any) {
        h->known = ms;
        h->known_any = 1;
    }
    if (now == NULL) {
        if (ms - h->known < BW_DISCORD_LOADING_MS) {
            return 0;
        }
        now = unknown;
    }
    if (h->any && same(now, &h->shown)) {
        h->waiting = 0;
        return 0;
    }
    if (!h->waiting || !same(now, &h->next)) {
        h->next = *now;
        h->since = ms;
        h->waiting = 1;
    }
    if (h->any && ms - h->since < BW_DISCORD_SETTLE_MS) {
        return 0;
    }
    h->shown = h->next;
    h->any = 1;
    h->waiting = 0;
    return 1;
}
