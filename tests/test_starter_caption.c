/*
 * tests/test_starter_caption.c -- the type's word in the starter screen's
 * caption (sdk/starter_caption.c, bw_starter_swap_type), with each language's
 * own sentence and words.
 */
#include <stdio.h>
#include <string.h>

#include "starter_caption.h"

static int g_bad;

/* UTF-8 (up to three bytes) to the game's units, 0xFFFF at the end */
static void units(const char *s, u16 *out)
{
    const unsigned char *p = (const unsigned char *)s;

    while (*p != 0) {
        if (*p < 0x80) {
            *out++ = *p++;
        } else if (*p < 0xE0) {
            *out++ = (u16)((p[0] & 0x1F) << 6 | (p[1] & 0x3F));
            p += 2;
        } else {
            *out++ = (u16)((p[0] & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F));
            p += 3;
        }
    }
    *out = 0xFFFFu;
}

static void check(const char *text, const char *was, const char *now, const char *want, u32 cap, int done)
{
    u16 t[128], a[32], b[32], w[128];
    u32 n = 0;

    units(text, t);
    units(was, a);
    units(now, b);
    units(want, w);
    if (bw_starter_swap_type(t, cap, a, b) != done) {
        printf("FAIL: '%s' %s -> %s: wrong answer\n", text, was, now);
        g_bad++;
        return;
    }
    while (w[n] != 0xFFFFu) {
        n++;
    }
    if (memcmp(t, w, (n + 1) * sizeof *t) != 0) {
        printf("FAIL: '%s' %s -> %s: not '%s'\n", text, was, now, want);
        g_bad++;
    }
}

int main(void)
{
    check("The Water-type Pokémon", "Water", "Normal", "The Normal-type Pokémon", 128, 1);
    check("The Grass-type Pokémon", "Grass", "Dragon", "The Dragon-type Pokémon", 128, 1);
    check("Pflanzen-Pokémon", "Pflanze", "Drachen", "Drachen-Pokémon", 128, 1);
    check(" Wasser-Pokémon", "Wasser", "Pflanze", " Pflanzen-Pokémon", 128, 1);
    check("es un Pokémon de tipo Agua.", "Agua", "Eléctrico", "es un Pokémon de tipo Eléctrico.", 128, 1);
    check(" Pokémon de type Plante", "Plante", "Ténèbres", " Pokémon de type Ténèbres", 128, 1);
    check("un Pokémon di tipo Erba!", "Erba", "Coleott.", "un Pokémon di tipo Coleottero!", 128, 1);
    check("みずタイプの ポケモン", "みず", "ドラゴン", "ドラゴンタイプの ポケモン", 128, 1);
    check("풀타입 포켓몬", "풀", "에스퍼", "에스퍼타입 포켓몬", 128, 1);
    /* a mod's own line stays */
    check("An Electric-type Pokémon", "Water", "Normal", "An Electric-type Pokémon", 128, 0);
    /* no word, and no room */
    check("The Water-type Pokémon", "Water", "", "The Water-type Pokémon", 128, 0);
    check("Water", "Water", "Electric", "Water", 8, 0);
    check("Water", "Water", "Electric", "Electric", 9, 1);
    if (g_bad == 0) {
        printf("starter caption: ok\n");
    }
    return g_bad != 0;
}
