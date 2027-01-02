/*
 * sdk/mod_rule/rule.h -- what the files of sdk/mod_rule/ share.
 *
 * The rule interpreter (../mod_rule.h, docs/mod-rules-language.md): a rule
 * file is read into a tree once (scan.c, parse.c), and an event runs the
 * rules bound to it (run.c, eval.c, action.c).
 *
 * A rule is a guarded action at one event: "on a faint, subtract 1000
 * money", "refuse a second catch on a route".  These files are the whole of
 * the rule layer: they read a rule file, parse it, check every name and
 * type against the port's own tables, compile it, and run it when its
 * event fires.
 *
 * The language is docs/mod-rules-language.md; the reasons are in
 * docs/mod-rules.md; the events are in docs/mod-events.md, section 1, the
 * payload fields in docs/mod-payloads.md, and the state values a rule may
 * read and write in docs/mod-rules-language.md, section 3.  The manifest key
 * that binds a rule to its event is `rule = <event> <path>`
 * (docs/mod-state.md, section 3; docs/mod-interface.md, section 3).
 *
 * What these files own
 * --------------------
 *
 *   - the name tables: the events, the payload fields and the state fields;
 *   - the parser and the checker: the grammar of the language document's
 *     section 2, and the load check that every name, type and target is
 *     known before the rule ever runs;
 *   - the interpreter: the guards, the actions and the step budget
 *     (section 4);
 *   - the registry: the rules of an event, in load order (section 4).
 *
 * What it needs from the other layers
 * -----------------------------------
 *
 *   - the event dispatch (sdk/mod_event.h): a rule is a handler like any
 *     other, so the rules are registered with the dispatch and run with the
 *     mods' own handlers, in load order; a rule's refusal counts like a
 *     handler's refusal;
 *   - the state calls (sdk/mod_state.h): every state value a rule reads or
 *     writes goes through the port's own table, never around it;
 *   - the message service (sdk/mod_message.h): the `message` action;
 *   - the peer sessions (sdk/mod_net.h): the `send` action.  The rule
 *     layer reaches the session service through the seam the port
 *     installs (bw_mod_rule_set_send); with no seam it calls the session
 *     service's own call, so the action reaches the service either way;
 *   - the saved-data layer's namespace (sdk/mod_savedata.c): the mod that
 *     is calling.  The session service keys a message by it, so the rule
 *     layer sets it around the send.
 *
 * How a rule runs
 * ---------------
 *
 * A rule is a handler like any other: the dispatch holds one handler for
 * every event that has rules, and that handler runs the rules of the
 * event, in load order.  A rule's refusal counts like a handler's
 * refusal, and a refusal does not stop the later rules.
 *
 * How the port is wired to it
 * ---------------------------
 *
 *   - the manifest's `rule` lines are bound at load, in the mod's load
 *     order (bw_mod_rule_bind_manifest);
 *   - the reset drops the rules with the dispatch's own reset: the rules
 *     are registered as handlers, so a reset of the dispatch empties them
 *     too, and the rules are bound again when the mods are loaded again;
 *   - the mod's cells are stored through the saved-data layer: the port
 *     installs the two calls of bw_mod_rule_set_cells_io, and they reach
 *     the cells' own file, under a namespace derived from the mod's own;
 *   - the peer send: the port installs its own call with
 *     bw_mod_rule_set_send when it wants its own policy; the rule layer
 *     calls the session service itself when there is none.
 */

#ifndef BW_SDK_MOD_RULE_RULE_H
#define BW_SDK_MOD_RULE_RULE_H

#include "../mod_api.h"
#include "../mod_event.h"
#include "../mod_menu.h"
#include "../mod_message.h"
#include "../mod_net.h"
#include "../mod_rule.h"
#include "../battle_gimmick.h"
#include "../battle_text.h"
#include "../battle_weather.h"
#include "../terrain_table.h"
#include "../vfs.h"
#include "../mod_state.h"
#include "../mod_strings.h"
#include "../mod_table.h"
#include "../mod_v7.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* The limits                                                          */
/* ------------------------------------------------------------------ */

/*
 * The bounds the port keeps.  A rule that is over one of them is refused
 * at load, with the reason in the report.  Every bound is a load-time
 * bound, so a loaded rule cannot run long: the language has no loop, and
 * the interpreter's own budget (the step budget of section 4) is the
 * backstop.
 */

/* The largest rule file the port reads. */
#define BW_RULE_FILE_MAX        (64u * 1024u)

/* How many rules the port holds at once, over every event together. */
#define BW_RULE_MAX             1024u

/* The event ids of sdk/mod_api.h go up to BW_EVENT_BATTLE_GIMMICK_END (133); the
 * room is the event layer's (sdk/mod_event.c, 160).  At 128 the rules of
 * setting.button (128) were never bound. */
#define BW_RULE_KINDS_MAX       160u

/*
 * How many nodes one rule's expressions may hold together.  The bound is
 * above the step budget, so a rule that is over it compiles and stops at
 * the budget when it runs (the language document, section 4).
 */
#define BW_RULE_NODES_MAX       1024u

/* How many guards one rule may have. */
#define BW_RULE_GUARDS_MAX      32u

/* How many actions one rule may have. */
#define BW_RULE_ACTIONS_MAX     32u

/* How deep an expression may nest. */
#define BW_RULE_DEPTH_MAX       32u

/* The length of a name, a rule's name and a namespace. */
#define BW_RULE_NAME_MAX        64u

/* The length of a text literal. */
#define BW_RULE_TEXT_MAX        256u

/* The length of one line of a rule file. */
#define BW_RULE_LINE_MAX        4096u

/* How many cells one mod may keep. */
#define BW_RULE_CELLS_MAX       32u

/* The length of a cell's name. */
#define BW_RULE_CELL_NAME_MAX   32u

/* How many keys one keyed cell holds (the language document, section 5). */
#define BW_RULE_CELL_KEYS_MAX   1024u

/* How many mods' cells the port holds at once. */
#define BW_RULE_OWNERS_MAX      16u

/*
 * The longest namespace the saved-data layer accepts (sdk/mod_savedata.c):
 * one path component, and at most 64 characters.
 */
#define BW_RULE_NS_MAX          64u

/*
 * The suffix the cells' own namespace carries.  The cells live in a file of
 * their own, under a namespace derived from the mod's, so that a rule that
 * writes a cell never writes over the mod's own payload.
 */
#define BW_RULE_CELLS_SUFFIX    "-rules"

/*
 * The step budget of the language document, section 4: a step is one
 * operator or one action.
 */
#define BW_RULE_STEPS_MAX       256u

/* The version of the rule language this port reads. */
#define BW_RULE_LANGUAGE_VERSION 1u

/* The version of the compiled form; it never leaves the port. */
#define BW_RULE_FORM_VERSION    1u

/* ------------------------------------------------------------------ */
/* The port-internal API                                              */
/* ------------------------------------------------------------------ */

/* The API is in sdk/mod_rule.h: the event names, the bind, run, reset and
 * count calls, and the two seams the port installs (the peer send and the
 * cells' file).
 */

/* ------------------------------------------------------------------ */
/* The value types                                                     */
/* ------------------------------------------------------------------ */

/*
 * The four types of the language document, section 2:
 *
 *   int   a 32-bit signed value: every numeric payload and state field
 *   bool  true or false: the literals, the comparisons and the flags
 *   text  a string literal (the payload carries no text field yet)
 *   mon   a Pokemon reference: a BwMonRef payload field
 */
enum {
    BW_RULE_T_INT = 0,
    BW_RULE_T_BOOL = 1,
    BW_RULE_T_TEXT = 2,
    BW_RULE_T_MON = 3
};

/* The operators of the expression grammar. */
enum {
    BW_RULE_OP_NUM = 0,     /* a number */
    BW_RULE_OP_BOOL,        /* true or false */
    BW_RULE_OP_TEXT,        /* a string literal */
    BW_RULE_OP_EVENT,       /* event.<field> */
    BW_RULE_OP_STATE,       /* a state field */
    BW_RULE_OP_CELL,        /* state.<cell> */
    BW_RULE_OP_SETTING,     /* setting.<key> */
    BW_RULE_OP_TABLE,       /* table.<name>[key] */
    BW_RULE_OP_NEG,         /* - */
    BW_RULE_OP_NOT,         /* ! */
    BW_RULE_OP_ADD,         /* + */
    BW_RULE_OP_SUB,         /* - */
    BW_RULE_OP_MUL,         /* * */
    BW_RULE_OP_DIV,         /* / */
    BW_RULE_OP_MOD,         /* % */
    BW_RULE_OP_MIN,         /* min(a, b) */
    BW_RULE_OP_MAX,         /* max(a, b) */
    BW_RULE_OP_EQ,          /* == */
    BW_RULE_OP_NE,          /* != */
    BW_RULE_OP_LT,          /* < */
    BW_RULE_OP_LE,          /* <= */
    BW_RULE_OP_GT,          /* > */
    BW_RULE_OP_GE,          /* >= */
    BW_RULE_OP_AND,         /* && */
    BW_RULE_OP_OR,          /* || */
    BW_RULE_OP_STRING,      /* @<key>: text the key's line; left: the first
                             * value (an OP_ARG), or BW_RULE_NO_NODE */
    BW_RULE_OP_ARG,         /* one value of @<key>(...): left the value,
                             * right the next OP_ARG or BW_RULE_NO_NODE */
    BW_RULE_OP_NAME         /* {mon:...} and its like in a text: ival which name, left the value */
};

/* The actions of the language document, section 2. */
enum {
    BW_RULE_ACT_REFUSE = 0, /* refuse */
    BW_RULE_ACT_SET,        /* set <target> <expr> */
    BW_RULE_ACT_ADD,        /* add <target> <expr> */
    BW_RULE_ACT_SUB,        /* sub <target> <expr> */
    BW_RULE_ACT_MESSAGE,    /* message <expr> */
    BW_RULE_ACT_SEND,       /* send <expr> */
    BW_RULE_ACT_RELEASE,    /* release <mon or party position> */
    BW_RULE_ACT_GIVE,       /* give <item> <count> */
    BW_RULE_ACT_BOX,        /* box <mon or party position> <box> */
    BW_RULE_ACT_WITHDRAW,   /* withdraw <box> <slot> */
    BW_RULE_ACT_GIFT,       /* gift "<card file>" */
    BW_RULE_ACT_ASK,        /* ask <text> [<tag>] */
    BW_RULE_ACT_BATTLE      /* battle <verb> <values> (docs/battle-code.md) */
};

/* The kinds of a target. */
enum {
    BW_RULE_TGT_EVENT = 0,  /* event.<field> */
    BW_RULE_TGT_STATE,      /* a state field */
    BW_RULE_TGT_CELL        /* state.<cell> */
};

/* The kinds of a payload field. */
enum {
    BW_RULE_FK_INT = 0,     /* a number */
    BW_RULE_FK_MON,         /* a BwMonRef */
    BW_RULE_FK_ARRAY        /* an array: a rule cannot read it */
};

/* The flags of a payload field. */
#define BW_RULE_FF_MOD     0x01u   /* the field is marked *mod: writable */

#define BW_RULE_FF_SIGNED  0x02u   /* the field is a signed number */

/* The index that means "no node". */
#define BW_RULE_NO_NODE    0xFFFFu

/* ------------------------------------------------------------------ */
/* The name tables                                                     */
/* ------------------------------------------------------------------ */

/*
 * One payload field: its name, where it sits in the payload and what it
 * is.  The offsets come from the payload structs of sdk/mod_api.h, so a
 * field that moves in the ABI moves here too, and the compiler says so.
 */
typedef struct BwRuleField {
    const char *name;
    u16         offset;
    u8          size;
    u8          kind;    /* BW_RULE_FK_* */
    u8          flags;   /* BW_RULE_FF_* */
} BwRuleField;

#define BW_RULE_FIELD(STRUCT, FIELD, KIND, FLAGS)                      \
    {                                                                   \
        .name = #FIELD,                                                 \
        .offset = (u16)offsetof(STRUCT, FIELD),                         \
        .size = (u8)sizeof(((STRUCT *)0)->FIELD),                       \
        .kind = (u8)(KIND),                                             \
        .flags = (u8)(FLAGS)                                            \
    }

/*
 * One event: its name, whether it can be refused (the "Refuse" column of
 * docs/mod-events.md, section 1) and its payload fields.
 */
typedef struct BwRuleEvent {
    u32                kind;
    const char        *name;
    int                refusable;
    const BwRuleField *fields;
    u16                field_count;
} BwRuleEvent;

/* ------------------------------------------------------------------ */
/* The state fields                                                    */
/* ------------------------------------------------------------------ */

/*
 * The state fields of the language document, section 3.  Each one is
 * reached through the port's own state calls (sdk/mod_state.h), never
 * around them.
 *
 *   kind       what the subscript means
 *   writable   the direction column says the field may be written
 *   readable   the port can answer the field today
 *   writable_ok the port can write the field today
 *   mon_field  the game's field id, for the fields that name one Pokemon
 */
enum {
    BW_RULE_SK_PLAIN = 0,   /* no subscript */
    BW_RULE_SK_MON,         /* a Pokemon: the subscript is a mon */
    BW_RULE_SK_INT,         /* the subscript is a number */
    BW_RULE_SK_MON_INT      /* two: a Pokemon and a number, `knows[m, 33]` */
};

typedef struct BwRuleStateField {
    const char *name;
    u8          kind;
    u8          writable;
    u8          readable;
    u8          writable_ok;
    u32         mon_field;  /* the game's field id, or 0 */
} BwRuleStateField;

/*
 * The game's own field ids (POKE_TOOL_GetPartyValue), the ones
 * docs/mod-events.md, section 4, names.  The personality is not in the
 * ABI's enum, but it is the game's own id for the same accessor, and the
 * shiny test needs it.
 */
#define BW_RULE_MON_PERSONALITY  0x00u

/* ------------------------------------------------------------------ */
/* The compiled form                                                   */
/* ------------------------------------------------------------------ */

/* One node of an expression. */
typedef struct BwRuleNode {
    u8          op;      /* BW_RULE_OP_* */
    u8          type;    /* the type of the value */
    u16         left;    /* the left operand */
    u16         right;   /* the right operand */
    u16         sub;     /* the subscript, or BW_RULE_NO_NODE */
    s32         ival;    /* a number or a flag */
    const char *text;    /* a literal's text, a field's name, a cell's name */
    u8          field;   /* the payload field index */
    u8          state;   /* the state field index */
} BwRuleNode;

/* One action of a rule. */
typedef struct BwRuleAction {
    u8          op;      /* BW_RULE_ACT_* */
    u8          tkind;   /* BW_RULE_TGT_* */
    u8          field;   /* the payload field index */
    u8          state;   /* the state field index */
    u16         expr;    /* the expression */
    u16         sub;     /* the subscript, or BW_RULE_NO_NODE */
    const char *cell;    /* the cell's name */
    const u8   *card;    /* gift: the card file's bytes, kept by the rule */
    u16         third;   /* battle: the third value, or BW_RULE_NO_NODE */
    u16         fourth;  /* battle: the fourth value, or BW_RULE_NO_NODE */
    u8          verb;    /* battle: BW_RULE_BV_* */
    u8          npoints; /* battle field_add: the events it answers */
    const u16  *points;  /*   (kept by the rule) */
} BwRuleAction;

/* The verbs of the battle action: each one of the battle services. */
enum {
    BW_RULE_BV_HEAL = 0,    /* heal <battle id> <hp> */
    BW_RULE_BV_DAMAGE,      /* damage <battle id> <hp> */
    BW_RULE_BV_STAT,        /* stat <battle id> <stat> <stages> */
    BW_RULE_BV_STATUS,      /* status <battle id> <status> <turns> */
    BW_RULE_BV_CURE,        /* cure <battle id> <status> */
    BW_RULE_BV_TYPES,       /* types <battle id> <type> <type> */
    BW_RULE_BV_WEATHER,     /* weather <weather> <turns> */
    BW_RULE_BV_FLINCH,      /* flinch <battle id> <chance> */
    BW_RULE_BV_COUNTER,     /* counter <battle id> <counter> <value> */
    BW_RULE_BV_ITEM,        /* item <battle id> <item> */
    BW_RULE_BV_LINE,        /* line <set> <line> <battle id> */
    BW_RULE_BV_BANNER,      /* banner <battle id> <show> */
    BW_RULE_BV_FIELD_ADD,   /* field_add <kind> <side> <id> <event names> */
    BW_RULE_BV_FIELD_REMOVE, /* field_remove <kind> <side> <id> */
    BW_RULE_BV_TERRAIN,     /* terrain <terrain> <turns> <ratio> <hp> */
    BW_RULE_BV_TERRAIN_END, /* terrain_end */
    BW_RULE_BV_MORE         /* from here on: sdk/battle_more.h's, by their number */
};

/* One bound rule. */
typedef struct BwRule {
    u32           kind;       /* the event it binds */
    u32           api;        /* the api its mod states */
    const BwRuleEvent *event;  /* the event's row */
    char          name[BW_RULE_NAME_MAX];
    char          label[BW_RULE_NAME_MAX];
    char          ns[BW_RULE_NS_MAX + 1u];   /* the mod's namespace */
    char         *text;       /* the file's text: the names point into it */
    const char   *base;       /* while the rule is compiled: the folder a
                               * `gift` action's file is named from */
    const char   *root;       /* the mod's folder, kept when the rule names
                               * a line of its strings files (@<key>) */
    char        **strings;    /* the copies the rule keeps */
    u32           string_count;
    u32           string_cap;
    BwRuleNode   *nodes;
    u32           node_count;
    u32           node_cap;
    u16           guards[BW_RULE_GUARDS_MAX];
    u32           guard_count;
    BwRuleAction  actions[BW_RULE_ACTIONS_MAX];
    u32           action_count;
    int           uses_cells;    /* the rule reads or writes a cell */
    int           budget_reported;
    int           runtime_reported;
    int           send_reported;  /* the send's own report is done */
} BwRule;

/* ------------------------------------------------------------------ */
/* The mod's own cells                                                 */
/* ------------------------------------------------------------------ */

/*
 * A cell is the mod's own data: `state.<cell>` is a number and
 * `state.<cell>[<key>]` is a table of numbers (the language document,
 * section 3).  The cells live in the mod's saved data, so they follow the
 * game save (docs/mod-state.md).
 */
typedef struct BwRuleCell {
    char name[BW_RULE_CELL_NAME_MAX];
    int  keyed;      /* 1 when the cell is a table */
    s32  value;      /* the number of a plain cell */
    s32 *keys;       /* the keys of a table */
    s32 *values;     /* the values of a table */
    u32  count;
    u32  cap;
} BwRuleCell;

/* The cells of one mod, under its state namespace. */
typedef struct BwRuleOwner {
    char       ns[BW_RULE_NS_MAX + 1u];         /* the mod's namespace */
    char       file_ns[BW_RULE_NS_MAX + 1u];     /* the cells' own namespace */
    BwRuleCell cells[BW_RULE_CELLS_MAX];
    u32        cell_count;
    int        loaded;
    int        own_file;    /* the cells' file is the rule layer's own */
    int        old_file;    /* the file there is an older game's: written over at the save */
    int        reported;
} BwRuleOwner;

/* ------------------------------------------------------------------ */
/* The small helpers                                                   */
/* ------------------------------------------------------------------ */

/* The bits of a u32 read as a signed number, without a cast that is
 * implementation defined. */
static inline s32 as_s32(u32 v)
{
    s32 r;

    memcpy(&r, &v, sizeof r);
    return r;
}

/* ------------------------------------------------------------------ */
/* The scanner                                                         */
/* ------------------------------------------------------------------ */

/* The tokens of one line. */
enum {
    BW_RULE_TK_END = 0,
    BW_RULE_TK_IDENT,
    BW_RULE_TK_NUMBER,
    BW_RULE_TK_STRING,
    BW_RULE_TK_LPAREN,
    BW_RULE_TK_RPAREN,
    BW_RULE_TK_LBRACKET,
    BW_RULE_TK_RBRACKET,
    BW_RULE_TK_DOT,
    BW_RULE_TK_OP,
    BW_RULE_TK_AT,          /* @<key>: a line of the mod's strings files */
    BW_RULE_TK_COMMA        /* the values of @<key>(<expr>, <expr>) */
};

typedef struct BwRuleToken {
    int    kind;
    s32    ival;
    char   text[BW_RULE_TEXT_MAX + 1u];
} BwRuleToken;

typedef struct BwRuleScan {
    const char *p;
    const char *end;
} BwRuleScan;

/* ------------------------------------------------------------------ */
/* The parser                                                          */
/* ------------------------------------------------------------------ */

/* The parser's state. */
typedef struct BwRuleParse {
    BwRule      *rule;
    const BwRuleEvent *event;   /* the event the rule binds */
    BwRuleScan   scan;
    BwRuleToken  tok;           /* the current token */
    char         err[192];
    int          err_line;
    int          depth;
} BwRuleParse;

/* Whether the type reads as a number. */
static inline int type_is_number(int t)
{
    return t == BW_RULE_T_INT || t == BW_RULE_T_BOOL;
}

/* ------------------------------------------------------------------ */
/* The targets                                                        */
/* ------------------------------------------------------------------ */

/* A target of an action. */
typedef struct BwRuleTarget {
    u8          kind;    /* BW_RULE_TGT_* */
    u8          field;   /* the payload field index */
    u8          state;   /* the state field index */
    u16         sub;     /* the subscript, or BW_RULE_NO_NODE */
    const char *cell;    /* the cell's name */
} BwRuleTarget;

/* ------------------------------------------------------------------ */
/* The interpreter                                                     */
/* ------------------------------------------------------------------ */

/* One value of the interpreter. */
typedef struct BwRuleValue {
    u8          type;
    s32         i;
    BwMonRef    mon;
    const char *text;
} BwRuleValue;

/* The interpreter's state, one firing of one rule. */
typedef struct BwRuleVm {
    BwRule      *rule;
    BwEvent     *event;
    BwRuleOwner *owner;
    u32          steps;
    int          budget;    /* the step budget was reached */
    int          refused;
} BwRuleVm;

/* One step of the budget.  Returns 0, or -1 when the budget is gone. */
static inline int vm_step(BwRuleVm *vm)
{
    if (vm->steps >= BW_RULE_STEPS_MAX) {
        vm->budget = 1;
        return -1;
    }
    vm->steps++;
    return 0;
}

/* The value's truth: a number is true when it is not zero. */
static inline int value_truth(const BwRuleValue *v)
{
    switch (v->type) {
    case BW_RULE_T_BOOL: return v->i != 0;
    case BW_RULE_T_INT:  return v->i != 0;
    default:             return 0;
    }
}

/* The value's number: a bool reads as its number. */
static inline s32 value_number(const BwRuleValue *v)
{
    return v->i;
}

/* The texts @<key>(...) makes, one a buffer in turn: the values of one
 * text may themselves be such texts.  Rules run on the game's thread, one
 * at a time. */
#define BW_RULE_FILLS 8u

/* The arithmetic, without an overflow that is undefined. */
static inline s32 arith_add(s32 a, s32 b)
{
    return as_s32((u32)a + (u32)b);
}

static inline s32 arith_sub(s32 a, s32 b)
{
    return as_s32((u32)a - (u32)b);
}

/* tables.c */
extern const BwRuleStateField g_rule_state_fields[];
const BwRuleEvent *rule_event_by_name(const char *name);
const BwRuleEvent *rule_event_by_kind(u32 kind);
const BwRuleField *rule_field_by_name(const BwRuleEvent *event,
                                        const char *name);
const BwRuleStateField *rule_state_by_name(const char *name);

/* rules.c */
extern BwRule *g_rule_lists[BW_RULE_MAX];
extern u32 g_rule_count;
extern BwRuleOwner g_rule_owners[BW_RULE_OWNERS_MAX];
extern u32 g_rule_owner_count;

/* cells.c */
extern s32 (*g_rule_cells_load)(const char *ns, void *buf, u32 size);
extern int (*g_rule_cells_store)(const char *ns, const void *buf, u32 size);
extern int (*g_rule_send)(const char *value);
BwRuleOwner *rule_owner_get(const char *ns);
s32 rule_cell_read(BwRuleOwner *owner, const char *name, int keyed, s32 key);
int rule_cell_write(BwRuleOwner *owner, const char *name, int keyed,
                      s32 key, s32 value);
extern int g_rule_new_game;     /* a new game not saved yet: the files are an older game's */
void rule_cells_store(BwRuleOwner *owner);
void rule_cells_load(BwRuleOwner *owner);

/* report.c */
void rule_report(const char *label, const char *name, int line,
                         const char *fmt, ...);
void rule_copy_str(char *dst, size_t size, const char *src);
const char *rule_string(BwRule *r, const char *text);

/* The names a text in quotes can have in it, {mon:event.mon} (docs/mod-rules-language.md). */
enum { BW_RULE_NAME_MON, BW_RULE_NAME_SPECIES, BW_RULE_NAME_MOVE, BW_RULE_NAME_ITEM, BW_RULE_NAME_ABILITY, BW_RULE_NAME_TYPE,
       BW_RULE_NAME_TRAINER, BW_RULE_NAME_NUMBER, BW_RULE_NAME_TEXT, BW_RULE_NAMES };

/* A rule is only looked at, no mod is loaded: names of the mods' tables are not known and count as right. */
extern int g_rule_look;
extern int g_rule_quiet;        /* `refuse quiet` ran (bw_mod_rule_quiet) */
char *rule_keep_block(BwRule *r, char *block);

/* scan.c */
int rule_scan_next(BwRuleScan *s, BwRuleToken *t, char *err, size_t err_size);

/* parse.c */
int rule_next_token(BwRuleParse *p);
int rule_parse_expr(BwRuleParse *p);
int rule_parse_action(BwRuleParse *p, const char *keyword);

/* file.c */
char *rule_read_file(const char *path, u32 *out_len);
int rule_parse_file(BwRule *rule, const char *text, u32 len,
                           const BwRuleEvent *event, int *out_line,
                           char *out_err, size_t out_err_size);

/* state.c */
void rule_runtime_problem(BwRuleVm *vm, const char *what);
int rule_state_mon(const BwRuleValue *v, BwMonRef *out);
int rule_state_read(const BwRuleStateField *f, const BwRuleValue *sub,
                      const BwRuleValue *second, s32 *out);
int rule_state_write(const BwRuleStateField *f, const BwRuleValue *sub,
                       s32 value);
void rule_event_read(const BwRuleEvent *event, u16 index, BwEvent *payload,
                       BwRuleValue *out);
int rule_event_write(const BwRuleEvent *event, u16 index, BwEvent *payload,
                       s32 value);

/* eval.c */
int rule_eval_node(BwRuleVm *vm, u32 index, BwRuleValue *out);

/* action.c */
int rule_do_action(BwRuleVm *vm, const BwRuleAction *a);

/* run.c */
int rule_handler(void *mod_state, BwEvent *event);

#endif /* BW_SDK_MOD_RULE_RULE_H */
