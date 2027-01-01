/*
 * games/bw2/ui/sets/title/logo_edge.c -- the outlines of Black 2's and White
 * 2's logos in all their languages, as numbers (tools/logo_edge.py makes them,
 * engine/ui/title/logo_edge.c draws with them).
 */
#include "theme_pages.h"

int bw_logo_edge(u32 key, UiLogoEdge *out);

static const struct {
    u32 key;
    int ground;
    const char *outline, *exact;
} k_logo[] = {
#include "logo_edge.inc"
};

int bw_logo_edge(u32 key, UiLogoEdge *out)
{
    int i;

    for (i = 0; i < (int)(sizeof k_logo / sizeof k_logo[0]); i++) {
        if (k_logo[i].key == key) {
            out->ground = k_logo[i].ground;
            out->outline = k_logo[i].outline;
            out->exact = k_logo[i].exact;
            return 1;
        }
    }
    return 0;
}

int bw2_logo_edges(void);
int bw2_logo_edges(void)
{
    return (int)(sizeof k_logo / sizeof k_logo[0]);
}
