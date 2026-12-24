/*
 * engine/platform/settings_ui/tabs.c -- the tabs, with one for each mod that asks for its own.
 */

#include "sui.h"

static const char *const k_tab_names[] = {
    "Display", "Layout", "Controls", "Sound", "Mods", "Network", "Extras",
    "Multiplayer", "Game", "Accessibility"
};

ModTab *g_sui_modtab;
int g_sui_modtab_n, g_sui_modtab_cap;

/* The mods the player switched off since the screen opened (their roots):
 * they run until the screen closes, but their tabs go at once.  Kept by
 * root, because the Mods section builds the list of mods again. */
static char **g_off_roots;
static int g_off_n, g_off_cap;

static int off_find(const char *root)
{
    int i;

    for (i = 0; root != NULL && i < g_off_n; i++) {
        if (strcmp(g_off_roots[i], root) == 0) {
            return i;
        }
    }
    return -1;
}

void sui_off_clear(void)
{
    while (g_off_n > 0) {
        free(g_off_roots[--g_off_n]);
    }
}

/* The player's switch of a mod changed to `on`. */
void sui_off_note(const char *root, int on)
{
    int i = off_find(root);
    size_t n = root != NULL ? strlen(root) + 1 : 0;

    if (root == NULL) {
        return;
    }
    if (on && i >= 0) {
        free(g_off_roots[i]);
        g_off_roots[i] = g_off_roots[--g_off_n];
    } else if (!on && i < 0) {
        if (g_off_n >= g_off_cap) {
            int cap = g_off_cap != 0 ? g_off_cap * 2 : 8;
            char **t = (char **)realloc(g_off_roots, (size_t)cap * sizeof(char *));

            if (t == NULL) {
                return;
            }
            g_off_roots = t;
            g_off_cap = cap;
        }
        if ((g_off_roots[g_off_n] = (char *)malloc(n)) != NULL) {
            memcpy(g_off_roots[g_off_n++], root, n);
        }
    }
}

void sui_modtabs_build(void)
{
    u32 i, k;

    g_sui_modtab_n = 0;
    for (i = 0; i < bw_mod_menu_count(); i++) {
        /* a mod switched off in the Mods section keeps running until the
         * screen closes, but its tabs go at once */
        if (!bw_mod_menu_running_at(i) || off_find(bw_mod_menu_root_at(i)) >= 0) {
            continue;
        }
        for (k = 0; k < bw_mod_menu_tab_count(i); k++) {
            if (g_sui_modtab_n >= g_sui_modtab_cap) {
                int cap = g_sui_modtab_cap != 0 ? g_sui_modtab_cap * 2 : 16;
                ModTab *t = (ModTab *)realloc(g_sui_modtab, (size_t)cap * sizeof(ModTab));

                if (t == NULL) {
                    return;         /* the tabs that do not fit are left out */
                }
                g_sui_modtab = t;
                g_sui_modtab_cap = cap;
            }
            g_sui_modtab[g_sui_modtab_n].mod = (int)i;
            g_sui_modtab[g_sui_modtab_n].tab = (int)k;
            g_sui_modtab_n++;
        }
    }
}

int sui_strip_count(void)
{
    return strip_fixed() + (in_game() ? 0 : g_sui_modtab_n);
}

int sui_strip_pos(int t)
{
    int i;

    if (t >= TAB_MOD_BASE) {
        return strip_fixed() + (t - TAB_MOD_BASE);
    }
    for (i = 0; i < strip_fixed(); i++) {
        if (strip_order()[i] == t) {
            return i;
        }
    }
    return t;                   /* a section off the strip (Multiplayer): its own number */
}

const char *sui_tab_title(int t)
{
    if (t >= TAB_MOD_BASE) {
        int k = t - TAB_MOD_BASE;

        return k < g_sui_modtab_n ? bw_mod_menu_tab_title((u32)g_sui_modtab[k].mod, (u32)g_sui_modtab[k].tab) : "";
    }
    return t >= 0 && t < TAB_COUNT ? ui_tr(k_tab_names[t]) : "";
}
