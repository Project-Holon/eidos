/*
 * sdk/mod_rule/cells.c -- the values a rule keeps (docs/mod-rules-language.md):
 * per owner, stored with the save.
 */

#include "rule.h"

/* The cells' own file, through the port's saved-data layer. */
s32 (*g_rule_cells_load)(const char *ns, void *buf, u32 size);
int (*g_rule_cells_store)(const char *ns, const void *buf, u32 size);

/* The report that the port has no store for the cells: once a session. */
static int g_cells_reported;

/* The peer session send, when the service is built. */
int (*g_rule_send)(const char *value);

/* The cells' payload: the magic, the version and the cells. */
#define BW_RULE_CELLS_MAGIC   "BWRC"
#define BW_RULE_CELLS_VERSION 1u
#define BW_RULE_CELLS_BUF_MAX (288u * 1024u)

/* ------------------------------------------------------------------ */
/* The cells                                                          */
/* ------------------------------------------------------------------ */

/*
 * The namespace the cells' own file lives under.
 *
 * The mod's own file holds the mod's own payload (docs/mod-state.md,
 * section 1), and the rule layer must not write over it: one file per mod
 * is the only isolation the port can give, and a rule that wrote a cell
 * would take the mod's own data with it.  So the cells live in a file of
 * their own, under a namespace derived from the mod's, which the
 * saved-data layer turns into its own folder and its own file.  That file
 * is named after the game save, so the cells still follow the game save
 * (the language document, section 5).
 *
 * The name is the mod's namespace with the suffix, cut so that it stays
 * inside the length the saved-data layer accepts.
 */
static void cells_namespace(char *out, size_t size, const char *ns)
{
    size_t n;
    size_t keep;

    if (size == 0) {
        return;
    }
    n = strlen(ns);
    keep = (size_t)BW_RULE_NS_MAX - (sizeof(BW_RULE_CELLS_SUFFIX) - 1u);
    if (n > keep) {
        n = keep;
    }
    if (n + sizeof(BW_RULE_CELLS_SUFFIX) > size) {
        n = (size > sizeof(BW_RULE_CELLS_SUFFIX))
                ? size - sizeof(BW_RULE_CELLS_SUFFIX) : 0u;
    }
    memcpy(out, ns, n);
    memcpy(out + n, BW_RULE_CELLS_SUFFIX, sizeof(BW_RULE_CELLS_SUFFIX));
}

/* The owner of the cells: the mod with this namespace. */
BwRuleOwner *rule_owner_get(const char *ns)
{
    u32 i;
    BwRuleOwner *o;

    for (i = 0; i < g_rule_owner_count; i++) {
        if (strcmp(g_rule_owners[i].ns, ns) == 0) {
            return &g_rule_owners[i];
        }
    }
    if (g_rule_owner_count >= BW_RULE_OWNERS_MAX) {
        return NULL;
    }
    o = &g_rule_owners[g_rule_owner_count++];
    memset(o, 0, sizeof(*o));
    rule_copy_str(o->ns, sizeof o->ns, ns);
    cells_namespace(o->file_ns, sizeof o->file_ns, ns);
    return o;
}

/* The cell with this name in this owner, or NULL. */
static BwRuleCell *cell_find(BwRuleOwner *owner, const char *name)
{
    u32 i;

    if (owner == NULL || name == NULL) {
        return NULL;
    }
    for (i = 0; i < owner->cell_count; i++) {
        if (strcmp(owner->cells[i].name, name) == 0) {
            return &owner->cells[i];
        }
    }
    return NULL;
}

/* The cell with this name, made when it is not there. */
static BwRuleCell *cell_make(BwRuleOwner *owner, const char *name)
{
    BwRuleCell *c = cell_find(owner, name);

    if (c != NULL) {
        return c;
    }
    if (owner == NULL || owner->cell_count >= BW_RULE_CELLS_MAX) {
        return NULL;
    }
    c = &owner->cells[owner->cell_count++];
    memset(c, 0, sizeof(*c));
    rule_copy_str(c->name, sizeof c->name, name);
    return c;
}

/* The value of a cell.  An unset cell reads 0 (the language document,
 * section 4). */
s32 rule_cell_read(BwRuleOwner *owner, const char *name, int keyed, s32 key)
{
    BwRuleCell *c = cell_find(owner, name);
    u32 i;

    if (c == NULL) {
        return 0;
    }
    if (!keyed) {
        return c->value;
    }
    for (i = 0; i < c->count; i++) {
        if (c->keys[i] == key) {
            return c->values[i];
        }
    }
    return 0;
}

/* Write a cell.  Returns 0, or -1 when the cell could not be made. */
int rule_cell_write(BwRuleOwner *owner, const char *name, int keyed,
                      s32 key, s32 value)
{
    BwRuleCell *c = cell_make(owner, name);
    u32 i;

    if (c == NULL) {
        return -1;
    }
    if (!keyed) {
        c->keyed = 0;
        c->value = value;
        return 0;
    }
    c->keyed = 1;
    for (i = 0; i < c->count; i++) {
        if (c->keys[i] == key) {
            c->values[i] = value;
            return 0;
        }
    }
    if (c->count >= BW_RULE_CELL_KEYS_MAX) {
        return -1;   /* the cell holds at most 1024 keys */
    }
    if (c->count >= c->cap) {
        u32 cap = c->cap == 0 ? 8u : c->cap * 2u;
        s32 *keys;
        s32 *values;

        if (cap > BW_RULE_CELL_KEYS_MAX) {
            cap = BW_RULE_CELL_KEYS_MAX;
        }
        keys = (s32 *)realloc(c->keys, (size_t)cap * sizeof(s32));
        if (keys == NULL) {
            return -1;
        }
        c->keys = keys;
        values = (s32 *)realloc(c->values, (size_t)cap * sizeof(s32));
        if (values == NULL) {
            return -1;
        }
        c->values = values;
        c->cap = cap;
    }
    c->keys[c->count] = key;
    c->values[c->count] = value;
    c->count++;
    return 0;
}

/* The cells' own file: the payload the port stores under the cells'
 * namespace. */
void rule_cells_store(BwRuleOwner *owner)
{
    u8 *buf;
    u32 size = 12u;
    u32 off;
    u32 i;

    if (owner == NULL || g_rule_cells_store == NULL) {
        return;
    }
    if (!owner->own_file) {
        /* The file holds something that is not the rule layer's, so the
         * cells are not written over it (docs/mod-state.md, section 1:
         * the file boundary is the only isolation the port can give). */
        return;
    }
    for (i = 0; i < owner->cell_count; i++) {
        size += BW_RULE_CELL_NAME_MAX + 12u +
                owner->cells[i].count * 8u;
    }
    buf = (u8 *)malloc(size);
    if (buf == NULL) {
        return;
    }
    memcpy(buf, BW_RULE_CELLS_MAGIC, 4);
    bw_wr32(buf + 4, BW_RULE_CELLS_VERSION);
    bw_wr32(buf + 8, owner->cell_count);
    off = 12u;
    for (i = 0; i < owner->cell_count; i++) {
        const BwRuleCell *c = &owner->cells[i];
        u32 j;

        memset(buf + off, 0, BW_RULE_CELL_NAME_MAX);
        memcpy(buf + off, c->name, strlen(c->name));
        off += BW_RULE_CELL_NAME_MAX;
        bw_wr32(buf + off, c->keyed ? 1u : 0u);
        off += 4u;
        bw_wr32(buf + off, (u32)c->value);
        off += 4u;
        bw_wr32(buf + off, c->count);
        off += 4u;
        for (j = 0; j < c->count; j++) {
            bw_wr32(buf + off, (u32)c->keys[j]);
            off += 4u;
            bw_wr32(buf + off, (u32)c->values[j]);
            off += 4u;
        }
    }
    (void)g_rule_cells_store(owner->file_ns, buf, off);
    free(buf);
}

/* The cells' own file, read back. */
void rule_cells_load(BwRuleOwner *owner)
{
    u8 *buf;
    s32 got;
    u32 off;
    u32 count;
    u32 i;

    if (owner == NULL || owner->loaded) {
        return;
    }
    owner->loaded = 1;
    if (g_rule_cells_load == NULL) {
        /* The port has given the layer no file for the cells, so the
         * cells live in memory for the run and the file is not ours to
         * write. */
        owner->own_file = 0;
        if (!g_cells_reported) {
            g_cells_reported = 1;
            rule_report(owner->ns, NULL, 0,
                        "the mod's cells are not saved: the port has no file "
                        "for them");
        }
        return;
    }
    buf = (u8 *)malloc(BW_RULE_CELLS_BUF_MAX);
    if (buf == NULL) {
        return;
    }
    got = g_rule_cells_load(owner->file_ns, buf, BW_RULE_CELLS_BUF_MAX);
    if (got <= 0 || (u32)got < 12u) {
        /* No file yet: the cells' file is ours to make. */
        owner->own_file = 1;
        free(buf);
        return;
    }
    if (memcmp(buf, BW_RULE_CELLS_MAGIC, 4) != 0) {
        /* The payload is not the rule layer's: the cells stay in memory,
         * the file is not ours, and the port is told once. */
        owner->own_file = 0;
        if (!owner->reported) {
            owner->reported = 1;
            rule_report(owner->ns, NULL, 0,
                        "the cells' file holds data that is not the rule "
                        "layer's, so the mod's cells are not saved");
        }
        free(buf);
        return;
    }
    owner->own_file = 1;
    if (g_rule_new_game) {
        owner->old_file = 1;
        free(buf);
        return;
    }
    if (bw_rd32(buf + 4) != BW_RULE_CELLS_VERSION) {
        free(buf);
        return;
    }
    count = bw_rd32(buf + 8);
    if (count > BW_RULE_CELLS_MAX) {
        free(buf);
        return;
    }
    off = 12u;
    owner->cell_count = 0;
    for (i = 0; i < count; i++) {
        char cname[BW_RULE_CELL_NAME_MAX + 1u];
        u32 keyed;
        u32 value;
        u32 keys;
        u32 j;

        if ((u32)got < off + BW_RULE_CELL_NAME_MAX + 12u) {
            break;
        }
        memcpy(cname, buf + off, BW_RULE_CELL_NAME_MAX);
        cname[BW_RULE_CELL_NAME_MAX] = '\0';
        off += BW_RULE_CELL_NAME_MAX;
        keyed = bw_rd32(buf + off);
        off += 4u;
        value = bw_rd32(buf + off);
        off += 4u;
        keys = bw_rd32(buf + off);
        off += 4u;
        if (keys > BW_RULE_CELL_KEYS_MAX ||
            (u32)got < off + keys * 8u) {
            break;
        }
        for (j = 0; j < keys; j++) {
            s32 k = as_s32(bw_rd32(buf + off));
            s32 v = as_s32(bw_rd32(buf + off + 4u));

            off += 8u;
            if (keyed != 0) {
                (void)rule_cell_write(owner, cname, 1, k, v);
            } else {
                (void)rule_cell_write(owner, cname, 0, 0, (s32)v);
            }
        }
        if (keyed == 0) {
            (void)rule_cell_write(owner, cname, 0, 0, as_s32(value));
        }
    }
    free(buf);
}
