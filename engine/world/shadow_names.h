/*
 * engine/world/shadow_names.h -- the shadows the map's artists painted, by the names they gave: what gives way to the
 * shadows of the sun and the moon, in the field (sdk/field_sun.c) and in a battle's map (map/mesh.c).
 */
#ifndef EIDOS_ENGINE_WORLD_SHADOW_NAMES_H
#define EIDOS_ENGINE_WORLD_SHADOW_NAMES_H

#include <string.h>

/* "kage" (Japanese for shadow) or "shadow" anywhere in a resource's name (16 bytes, zeros after a shorter one), or the
 * shadow under White Forest's trees */
static inline int says_shadow(const char *name)
{
    char t[17];
    int i;

    for (i = 0; i < 16 && name[i] != '\0'; i++) {
        t[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    }
    t[i] = '\0';
    /* (two do not say so: the shade under White Forest's trees, and the one under a tuft of tall grass) */
    return strstr(t, "kage") != NULL || strstr(t, "shadow") != NULL || strcmp(t, "wf_tree_k") == 0
           || strcmp(t, "kusa_ec3") == 0;
}

/* The pictures laid under a tree: its root, opaque, in a see-through round shadow.  They do not say so in their names:
 * these are all there are in the outdoor models (looked up one by one). */
static inline int tree_foot(const char *name)
{
    return strncmp(name, "ki02c", 16) == 0 || strncmp(name, "ki00c2", 16) == 0 || strncmp(name, "out25_ki04", 16) == 0
           || strncmp(name, "g_ki04", 16) == 0;
}

/* The leaves that drift high over White Forest: they cast nothing. */
static inline int leaves_aloft(const char *name)
{
    return strncmp(name, "bc_ha01", 16) == 0;
}

/* The leaves of a tree that lie level, one sheet over the other up to its top: these are all there are in the outdoor
 * models (looked up one by one).  They cast, but no shade is drawn on them, as on the leaves that stand: it would show
 * the sheets, as straight dark bands over a forest. */
static inline int leaf_sheet(const char *name)
{
    static const char *const k_names[] = {
        "ki00b2", "ki00d2", "ki02bx", "ki02dx", "ki03bx", "ki03dx", "out25_ki03", "out25_ki05", "out25_ki08", "out25_ki09",
        "out37_ki02",
    };
    unsigned i;

    for (i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
        if (strncmp(name, k_names[i], 16) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The tall grass of the field is two level sheets, 6 and 8 or 10 units over the ground.  The lower one casts for the
 * tuft, the upper one nothing (in a battle the grass stands up, and is no sheet). */
static inline int tuft_top(const char *name)
{
    return strncmp(name, "kusa_ec1", 16) == 0 || strncmp(name, "kusa_ec1s", 16) == 0;
}

static inline int tuft_sheet(const char *name)
{
    return strncmp(name, "kusa_ec2", 16) == 0 || strncmp(name, "kusa_ec2s", 16) == 0;
}

#endif /* EIDOS_ENGINE_WORLD_SHADOW_NAMES_H */
