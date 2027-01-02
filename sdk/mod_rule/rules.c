/*
 * sdk/mod_rule/rules.c -- the rules in force: compiled, bound to their events and
 * released.
 */

#include "rule.h"
#include "../vfs.h"

/* The bound rules, in load order. */
BwRule *g_rule_lists[BW_RULE_MAX];
u32     g_rule_count;

/* Which events the dispatch holds a rule handler for. */
static int g_kind_registered[BW_RULE_KINDS_MAX];

BwRuleOwner g_rule_owners[BW_RULE_OWNERS_MAX];
u32          g_rule_owner_count;

u32 bw_mod_rule_count(u32 kind)
{
    u32 i;
    u32 n = 0;

    for (i = 0; i < g_rule_count; i++) {
        if (g_rule_lists[i]->kind == kind) {
            n++;
        }
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* The compiled rule                                                  */
/* ------------------------------------------------------------------ */

/* Release a compiled rule and everything it holds. */
static void rule_release(BwRule *r)
{
    u32 i;

    if (r == NULL) {
        return;
    }
    for (i = 0; i < r->string_count; i++) {
        free(r->strings[i]);
    }
    free(r->strings);
    free(r->nodes);
    free(r->text);
    free(r);
}

/*
 * Read a rule file, parse it and check it.  The rule is made when it
 * passes; the caller owns it.  NULL when it does not, with the reason in
 * `err`, its line and the rule's name.
 */
static BwRule *rule_read(const char *path, const char *base,
                         const BwRuleEvent *event,
                         const char *ns, const char *label,
                         char *name, size_t name_size,
                         char *err, size_t err_size, int *err_line)
{
    BwRule *rule;
    char *text;
    u32 len = 0;
    int rc;

    name[0] = '\0';
    *err_line = 0;
    if (path == NULL || *path == '\0') {
        rule_copy_str(err, err_size, "the rule has no file");
        return NULL;
    }
    text = rule_read_file(path, &len);
    if (text == NULL) {
        snprintf(err, err_size, "the rule file %s could not be read", path);
        return NULL;
    }
    rule = (BwRule *)malloc(sizeof *rule);
    if (rule == NULL) {
        free(text);
        rule_copy_str(err, err_size, "no room for the rule");
        return NULL;
    }
    memset(rule, 0, sizeof *rule);
    rule->kind = event->kind;
    rule->event = event;
    rule->text = text;
    rule->base = base;
    rule_copy_str(rule->label, sizeof rule->label, label);
    rule_copy_str(rule->ns, sizeof rule->ns, ns);

    rc = rule_parse_file(rule, text, len, event, err_line, err, err_size);
    rule->base = NULL;      /* the caller's text: not kept */
    if (rc != 0) {
        rule_copy_str(name, name_size, rule->name);
        rule_release(rule);
        return NULL;
    }
    return rule;
}

/* The same, with the reason in the log. */
static BwRule *rule_compile(const char *path, const char *base,
                             const BwRuleEvent *event,
                             const char *ns, const char *label)
{
    char err[1280], name[64];
    int line;
    BwRule *rule = rule_read(path, base, event, ns, label, name, sizeof name, err, sizeof err, &line);

    if (rule == NULL) {
        rule_report(label, name[0] != '\0' ? name : NULL, line, "%s", err);
    }
    return rule;
}

int g_rule_look;
int g_rule_quiet;

int bw_mod_rule_quiet(void)
{
    const int was = g_rule_quiet;

    g_rule_quiet = 0;
    return was;
}

int bw_mod_rule_check(const char *path, const char *base, const char *event_name,
                      const char *ns, char *why, size_t why_size, int *line)
{
    const BwRuleEvent *event = rule_event_by_name(event_name);
    char name[64];
    BwRule *rule;

    *line = 0;
    if (event == NULL) {
        snprintf(why, why_size, "'%s' is not one of the port's events", event_name != NULL ? event_name : "");
        return -1;
    }
    /* (a mod with no `state` line runs under its name: sdk/mod_loader.c) */
    g_rule_look = 1;
    rule = rule_read(path, base, event, ns != NULL && ns[0] != '\0' ? ns : "mod", "", name, sizeof name, why, why_size, line);
    g_rule_look = 0;
    if (rule == NULL) {
        return -1;
    }
    rule_release(rule);
    return 0;
}

/* ------------------------------------------------------------------ */
/* A condition outside a rule                                         */
/* ------------------------------------------------------------------ */

void *bw_rule_condition_new(const char *text, u32 len, const char *ns, char *why, size_t why_size)
{
    BwRule *rule = (BwRule *)calloc(1, sizeof *rule);
    BwRuleParse p;
    int node;

    if (rule == NULL || (rule->text = (char *)malloc((size_t)len + 1u)) == NULL) {
        free(rule);
        rule_copy_str(why, why_size, "no room for the condition");
        return NULL;
    }
    memcpy(rule->text, text, len);
    rule->text[len] = '\0';
    rule->kind = BW_EVENT_BATTLE_CODE;
    rule->event = rule_event_by_kind(BW_EVENT_BATTLE_CODE);
    rule_copy_str(rule->ns, sizeof rule->ns, ns != NULL ? ns : "");
    rule_copy_str(rule->name, sizeof rule->name, "if");
    rule_copy_str(rule->label, sizeof rule->label, ns != NULL && ns[0] != '\0' ? ns : "a handler table");
    memset(&p, 0, sizeof p);
    p.rule = rule;
    p.event = rule->event;
    p.scan.p = rule->text;
    p.scan.end = rule->text + len;
    node = rule_next_token(&p) == 0 ? rule_parse_expr(&p) : -1;
    if (node >= 0 && (p.tok.kind != BW_RULE_TK_END || !type_is_number(rule->nodes[node].type))) {
        snprintf(p.err, sizeof p.err, "%s", p.tok.kind != BW_RULE_TK_END ? "the condition has more than it needs"
                                                                          : "the condition must be true or false");
        node = -1;
    }
    if (node < 0) {
        snprintf(why, why_size, "`if=[%.*s]`: %s", (int)(len < 120u ? len : 120u), text,
                 p.err[0] != '\0' ? p.err : "the condition does not read");
        rule_release(rule);
        return NULL;
    }
    rule->guards[0] = (u16)node;
    rule->guard_count = 1;
    return rule;
}

void bw_rule_condition_free(void *condition)
{
    rule_release((BwRule *)condition);
}

/* ------------------------------------------------------------------ */
/* The binding                                                        */
/* ------------------------------------------------------------------ */

/* The rules the dispatch holds a handler for. */
static int kind_register(u32 kind)
{
    u32 api;
    int rc;

    if (kind == 0 || kind >= BW_RULE_KINDS_MAX) {
        return -1;
    }
    if (g_kind_registered[kind]) {
        return 0;
    }
    /* (one handler for the rules of every mod: run_rule asks for the api of each) */
    api = bw_mod_event_registering_api();
    bw_mod_event_set_registering_api(0);
    rc = bw_mod_event_register(kind, rule_handler);
    bw_mod_event_set_registering_api(api);
    if (rc != 0) {
        fprintf(stderr, "eidos: the rule handler for the event %u was not "
                "bound\n", (unsigned int)kind);
        return -1;
    }
    g_kind_registered[kind] = 1;
    return 0;
}

/* Bind a rule file.  `base` is the folder a `gift` action names its card
 * file from: the mod's folder, or NULL for the rule file's own folder. */
static int rule_bind_in(u32 kind, const char *path, const char *base,
                        const char *ns, const char *label)
{
    const BwRuleEvent *event = rule_event_by_kind(kind);
    BwRule *rule;
    char own[1024];

    if (event == NULL) {
        rule_report(label, NULL, 0, "the event %u is not one of the port's "
                    "events", (unsigned int)kind);
        return -1;
    }
    if (g_rule_count >= BW_RULE_MAX) {
        rule_report(label, NULL, 0, "too many rules");
        return -1;
    }
    if (base == NULL && path != NULL) {
        /* the rule file's own folder */
        size_t n = strlen(path);

        while (n > 0 && path[n - 1u] != '/' && path[n - 1u] != '\\') {
            n--;
        }
        if (n > 0) {
            n--;
        }
        if (n < sizeof own) {
            memcpy(own, path, n);
            own[n] = '\0';
            base = own;
        }
    }
    rule = rule_compile(path, base, event, ns, label);
    if (rule == NULL) {
        return -1;
    }

    /* The rule's own cells: they are read once, when the rule is bound.
     * Only a rule that uses a cell touches the cells' file. */
    if (rule->uses_cells && rule->ns[0] != '\0') {
        BwRuleOwner *owner = rule_owner_get(rule->ns);

        if (owner != NULL) {
            rule_cells_load(owner);
        }
    }

    rule->api = bw_mod_event_registering_api();
    g_rule_lists[g_rule_count] = rule;
    g_rule_count++;
    kind_register(kind);
    return 0;
}

int bw_mod_rule_bind(u32 kind, const char *path, const char *ns,
                     const char *label)
{
    return rule_bind_in(kind, path, NULL, ns, label);
}

int bw_mod_rule_bind_manifest(const char *root, const char *dir_name,
                              const char *event_name, const char *rel_path,
                              const char *ns, const char *label)
{
    const BwRuleEvent *event = rule_event_by_name(event_name);
    char path[1024];
    int n;

    if (event == NULL) {
        rule_report(label, NULL, 0, "'%s' is not one of the port's events",
                    event_name != NULL ? event_name : "");
        return -1;
    }
    if (rel_path == NULL || *rel_path == '\0') {
        rule_report(label, NULL, 0, "the rule has no file");
        return -1;
    }
    if (root != NULL && *root != '\0') {
        /* The root the mod list holds is the mod's own folder (the vfs
         * splits it there: bw_add_mod_root takes the folder), so the rule's
         * path is relative to it, the way the library's is (the loader
         * joins the root and the manifest's `code`), or to the mod's folder
         * for the game (sdk/vfs.h). */
        n = bw_mod_own_path(path, sizeof path, root, rel_path);
    } else if (dir_name != NULL && *dir_name != '\0') {
        n = snprintf(path, sizeof path, "%s/%s", dir_name, rel_path);
    } else {
        n = snprintf(path, sizeof path, "%s", rel_path);
    }
    if (n < 0 || (size_t)n >= sizeof path) {
        rule_report(label, NULL, 0, "the rule's path is too long");
        return -1;
    }
    return rule_bind_in(event->kind, path,
                        root != NULL && *root != '\0' ? root :
                        (dir_name != NULL && *dir_name != '\0' ? dir_name : ""),
                        ns, label);
}

void bw_mod_rule_reset(void)
{
    u32 i;
    u32 j;

    for (i = 0; i < g_rule_count; i++) {
        rule_release(g_rule_lists[i]);
        g_rule_lists[i] = NULL;
    }
    g_rule_count = 0;
    memset(g_kind_registered, 0, sizeof g_kind_registered);

    for (i = 0; i < g_rule_owner_count; i++) {
        for (j = 0; j < g_rule_owners[i].cell_count; j++) {
            free(g_rule_owners[i].cells[j].keys);
            free(g_rule_owners[i].cells[j].values);
        }
    }
    memset(g_rule_owners, 0, sizeof g_rule_owners);
    g_rule_owner_count = 0;
    g_rule_new_game = 0;
}

/*
 * The game save in force changed: another save picked on the title, a New
 * Game, a multiplayer game (bw_mod_savedata_set_save).  A mod's cells are
 * the save's own (docs/mod-state.md: "switching saves switches the mod's
 * data with it"), so the ones in memory are forgotten, and each mod's are
 * read again from the new save's file by the next rule of it that runs
 * (bw_mod_rule_run's backstop).  Without this the cells read when the
 * rules were bound, at start-up, stayed in force for every save of the
 * session and were written over the other saves' files: a Nuzlocke's used
 * areas of one save let through, or blocked, the catches of another.
 */
void bw_mod_rule_save_changed(void)
{
    u32 i;
    u32 j;

    g_rule_new_game = 0;

    for (i = 0; i < g_rule_owner_count; i++) {
        BwRuleOwner *o = &g_rule_owners[i];

        for (j = 0; j < o->cell_count; j++) {
            free(o->cells[j].keys);
            free(o->cells[j].values);
        }
        memset(o->cells, 0, sizeof o->cells);
        o->cell_count = 0;
        o->loaded = 0;
        o->own_file = 0;
        o->old_file = 0;
        o->reported = 0;
    }
}

/*
 * A new game starts (game.new, sdk/mod_event_session.c): its cells are
 * empty.  A file under this save's name is an older game's; the first save
 * writes over it.
 */
int g_rule_new_game;

void bw_mod_rule_new_game(void)
{
    bw_mod_rule_save_changed();
    g_rule_new_game = 1;
}

/* A save is loaded (save.load).  After a new game that was never saved, the
 * files are the loaded save's own again. */
void bw_mod_rule_save_loaded(void)
{
    if (g_rule_new_game) {
        bw_mod_rule_save_changed();
    }
}

/*
 * The game's save is written (save.done, sdk/mod_event_session.c): the
 * cells go to their files with it.  A cell a rule sets between two saves is
 * in memory only, so a reset without saving takes it back with the rest of
 * the game (docs/mod-rules-language.md, section 5).
 */
void bw_mod_rule_save_cells(void)
{
    u32 i;

    for (i = 0; i < g_rule_owner_count; i++) {
        BwRuleOwner *o = &g_rule_owners[i];

        if (o->loaded && (o->cell_count != 0 || o->old_file)) {
            rule_cells_store(o);
            o->old_file = 0;
        }
    }
    g_rule_new_game = 0;
}

void bw_mod_rule_set_send(int (*send)(const char *value))
{
    g_rule_send = send;
}

void bw_mod_rule_set_cells_io(s32 (*load)(const char *ns, void *buf, u32 size),
                              int (*store)(const char *ns, const void *buf,
                                           u32 size))
{
    g_rule_cells_load = load;
    g_rule_cells_store = store;
}
