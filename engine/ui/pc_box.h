/*
 * engine/ui/pc_box.h -- the PC boxes in the one-screen layout: the box
 * program (engine/ui/pc_box.c) and what its interface (engine/ui/recipe_pc.c)
 * asks of it.
 *
 * In the one-screen layout the game's box application (overlay 170, BOX2)
 * does not run: its proc's three functions (stubs/ov/patch_ov170_box2_main.c)
 * start this program instead.  It keeps the game's data and rules (the box
 * save, the party, the Battle Box, the bag) and changes them through the
 * game's own functions, on the game's thread, the way BOX2 does
 * (src/game/ov170/box2_main.c: BOX2_MAIN_HandleMonPickup for the rules,
 * BOX2_MAIN_UpdateBoxSlots for a move, BOX2_SEQ_StateConfirmRelease and
 * BOX2_SEQ_StateReleaseMon for a release).  It runs the game's own summary,
 * bag and name entry as BOX2 does, on a proc system of its own.  The two
 * layouts never mix: the DS layouts keep the game's box.
 *
 * Slots: 0..29 the slots of a box, 30..35 the party (or the Battle Box in
 * mode 4).  A place is a slot and the box it is in (the box is ignored for
 * the party).
 */
#ifndef EIDOS_PC_BOX_H
#define EIDOS_PC_BOX_H

#include "port.h"

#define PCB_SLOT_PARTY0 30
#define PCB_SLOT_COUNT  36
#define PCB_BOXES_MAX   24

/* BoxParam.mode (the PC's menu, src/game/ov021/scrcmd_proc_fld.c; mode 5
 * from the Game Sync, src/game/ov000/event_gsync.c) */
enum {
    PCB_MODE_DEPOSIT = 0,
    PCB_MODE_WITHDRAW = 1,
    PCB_MODE_MOVE = 2,
    PCB_MODE_ITEMS = 3,
    PCB_MODE_BATTLE_BOX = 4,
    PCB_MODE_TUCK_IN = 5
};

/* Why a move is refused: the game's own codes (BoxWork.result, set by
 * BOX2_MAIN_HandleMonPickup), then the program's. */
enum {
    PCB_OK = 0,
    PCB_NO_BOX_FULL = 1,        /* The Box is full. */
    PCB_NO_MAIL = 2,            /* Mail cannot be moved! */
    PCB_NO_LAST = 3,            /* That's your last Pokemon! */
    PCB_NO_EGG_BATTLE_BOX = 4,  /* Eggs cannot be selected! */
    PCB_NO_LOCKED = 5,          /* Your Battle Box is locked. */
    PCB_NO_MOD = 6,             /* a mod refused it */
    PCB_NO_PARTY_FULL = 7,      /* Your party's full! */
    PCB_NO_EGG = 8,             /* You can't release an Egg. / An Egg can't hold an item. */
    PCB_NO_BAG_FULL = 9,        /* The Bag is full. */
    PCB_NO_ITEM = 10,           /* holds no item */
    PCB_NO_MAIL_TAKE = 11,      /* Mail can't be taken away. */
    PCB_NO_MAIL_HERE = 12,      /* It cannot hold Mail here. */
    PCB_NO_LOCKED_ITEMS = 13,   /* Your Battle Box is locked. Items cannot be given or taken. */
    PCB_NO_NOT_SLEEPY = 14,     /* This Pokemon doesn't seem sleepy now. */
    PCB_NO_BUSY = 15,           /* the program is still on the last request */
    PCB_NO_EMPTY = 16           /* no Pokemon there */
};

/* What a request asks for */
enum {
    PCB_REQ_NONE = 0,
    PCB_REQ_MOVE,               /* a: from slot, b: from box, c: to slot (-1: into box d), d: to box */
    PCB_REQ_MARK,               /* a: slot, b: box, c: the marks */
    PCB_REQ_RELEASE,            /* a: slot, b: box */
    PCB_REQ_ITEM_MOVE,          /* a, b: from; c, d: to (the items trade places) */
    PCB_REQ_ITEM_TAKE,          /* a: slot, b: box: the item into the bag */
    PCB_REQ_ITEM_GIVE,          /* a: slot, b: box: the game's bag, the item given */
    PCB_REQ_SUMMARY,            /* a: slot, b: box */
    PCB_REQ_NAME,               /* a: box: the game's name entry */
    PCB_REQ_WALLPAPER,          /* a: box, b: the wallpaper */
    PCB_REQ_TUCK_IN,            /* a: slot, b: box: the Game Sync's pick */
    PCB_REQ_EGG_FITS,           /* a: slot, b: box: the species its Bad Egg fits (pcbox_egg_fits) */
    PCB_REQ_EGG_AS,             /* a: slot, b: box, c: the species the egg becomes */
    PCB_REQ_LEAVE               /* a: BoxParam.result (1: the PC closes, 0: back to its menu) */
};

/* The program, as its interface sees it */
typedef struct PcBoxView {
    int active;                 /* the program runs */
    int sub;                    /* a game screen of its own is up (the summary, the bag, the name entry) */
    int mode;                   /* BoxParam.mode */
    int box_limit;              /* the boxes in use */
    int locked;                 /* the Battle Box is locked (BoxParam.linkMode) */
    int busy;                   /* a request is not done */
    u32 done_seq;               /* the last request done */
    int done_code;              /* its answer: PCB_OK or a PCB_NO_* */
    int done_kind;              /* its kind */
    int summary_pos;            /* the Pokemon the summary ended on (its slot), -1 */
    u32 subs_done;              /* the sub screens that have ended (a count) */
    u32 session;                /* one per opening of the box (a count) */
    void *game_data;
    void *box_save;
    void *party;
} PcBoxView;

/* the proc's functions (stubs/ov/patch_ov170_box2_main.c) */
int pcbox_init(void *proc, void *param, void **work_out);
int pcbox_main(void *work);
int pcbox_exit(void *proc, void *work);
int pcbox_owns(const void *work);

/* the interface's side */
void pcbox_view(PcBoxView *v);
int pcbox_current_box(void);
void pcbox_set_current_box(int box);
u32 pcbox_request(int kind, int a, int b, int c, int d);    /* its sequence number, 0 when busy */
int pcbox_check_move(int from, int from_box, int to, int to_box);   /* PCB_OK or why not */
int pcbox_check_release(int slot, int box);
int pcbox_check_item(int slot, int box, int take);          /* take: the item leaves; else one arrives */

/* a Bad Egg of the binding move fault (sdk/egg_repair.h) at a place */
int pcbox_egg(int slot, int box);
/* the species the last PCB_REQ_EGG_FITS found, and how many */
int pcbox_egg_fits(const u16 **species);

/* the data, read for drawing */
void *pcbox_mon(int slot, int box);                         /* the box data (BoxPokemon), NULL when empty */
void *pcbox_party_mon(int slot);                            /* a party slot's full data, NULL when empty */
u32 pcbox_mon_value(int slot, int box, u32 param);          /* POKE_TOOL_GetBoxValue, 0 when empty */
int pcbox_box_count(int box);
int pcbox_party_count(void);
int pcbox_wallpaper(int box);
int pcbox_wallpaper_count(void);                            /* the wallpapers the player may pick */
int pcbox_box_name(int box, u16 *out, int cap);             /* the saved name, code units; 0 when none */
int pcbox_sleepy(int slot, int box);                        /* mode 5: the Game Sync wants it */

#endif
