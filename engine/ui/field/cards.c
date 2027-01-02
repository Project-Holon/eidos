/*
 * engine/ui/field/cards.c -- the item, badge and Pokemon cards, and the picture of a
 * field move.
 */

#include "field.h"

extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));
extern u32 bw_ui_item_last(u32 *count, u32 *serial) WEAK;
extern void FILE_UTIL_ReadString(void *dst, u32 entry, u32 heap) WEAK;
extern u32 FILE_UTIL_GetItemParam(u32 item, u32 param, u32 heap) WEAK;
extern u32 ov021_FIELDMAP_GetHeapId(void *fieldMap) WEAK;

typedef struct ItemCard {
    u32 serial;             /* the item the card is for                    */
    u32 item;
    u32 pocket;
    char name[48];
    volatile int ready;
    void *fm;
} ItemCard;

static ItemCard g_item_card;
int g_field_item_card_drawn;   /* field_item_card drew this frame              */
static u32 g_item_seen;     /* the item serial last frame                 */
static u32 g_item_age;      /* frames since it changed                    */
static int g_item_show;     /* this message is the item's                 */
static int g_item_text;     /* a message was up last frame                */

typedef struct ItemStr { u16 capacity, length; u32 magic; u16 chars[64]; } ItemStr;

static void item_card_make(void *arg)
{
    ItemCard *k = (ItemCard *)arg;
    ItemStr s;
    u32 heap = ov021_FIELDMAP_GetHeapId != NULL ? ov021_FIELDMAP_GetHeapId(k->fm) : 0;

    k->name[0] = '\0';
    if (FILE_UTIL_ReadString != NULL) {
        s.capacity = 64;
        s.length = 0;
        s.magic = 0xB6F8D2ECu;
        s.chars[0] = 0xFFFFu;
        FILE_UTIL_ReadString(&s, k->item, heap);
        (void)ui_utf8(s.chars, 64, k->name, (int)sizeof k->name, UI_TEXT_LINES);
    }
    k->pocket = FILE_UTIL_GetItemParam != NULL ? FILE_UTIL_GetItemParam(k->item, 5, heap) : 99u;
    k->ready = 1;
}

/*
 * The badges: their cut-in (ov021 FLD3D_CI sequence 2 for the Trio Badge,
 * 4 to 10 for the Basic to the Legend Badge; 45 plays the Bolt Badge's
 * again) is the game's own, shown live as its other cut-ins are
 * (field_cutin_other): the badge case opens and the badge goes into its slot.
 * Once it ends, a card with the badge as the badge case draws it
 * (ui_badge_image), its name from the Trainer Card's texts (a/0/0/2 bank
 * 187, line 88 + 3 x badge, its first line) and "BADGE" stands over the
 * game's "received the ... Badge" message as an item's card does.
 */
static int g_badge_card;            /* 1 + the badge whose card stands      */
static int g_badge_card_text;       /* its message has been up              */
static u32 g_badge_card_age;

static int badge_of_sequence(int seq)
{
    return seq == 2 ? 0 : (seq >= 4 && seq <= 10) ? seq - 3 : seq == 45 ? 3 : -1;
}

/*
 * A theme with a page for it (field_note) draws the card itself, over what
 * the game says and after it: what there is to show is kept here until
 * field_note_page.  The large moment of a key item is the same note, from the
 * cut-in's flash on; the card it ends as goes on standing on the message.
 */
#define NOTE_GOES 12u                   /* frames a card has to leave */

static UiFieldNote g_note;
static u32 g_note_from, g_note_wanted;  /* the frames it began at, and was last there */
static char g_note_name[48], g_note_sort[48];

static int note_want(int kind, const UiImage *icon, const char *name, const char *sort, u32 count, int large)
{
    const u32 now = eidos_ui_frame_in()->frame;
    UiFieldNote *m = &g_note;

    if (!UI_THEME_PAGE(field_note)) {
        return 0;
    }
    if (now - g_note_wanted > 2u || strcmp(g_note_name, name) != 0) {
        memset(m, 0, sizeof *m);
        g_note_from = now;
        snprintf(g_note_name, sizeof g_note_name, "%s", name);
    }
    g_note_wanted = now;
    snprintf(g_note_sort, sizeof g_note_sort, "%s", sort != NULL ? sort : "");
    m->kind = kind;
    m->icon = icon;
    m->name = g_note_name;
    m->sort = g_note_sort;
    m->count = (int)count;
    m->large |= large;
    return 1;
}

void field_note_page(EidosUiCtx *c, const EidosUiFrame *in, int foot)
{
    UiFieldNote *m = &g_note;
    const u32 gone = in->frame - g_note_wanted;

    if (!UI_THEME_PAGE(field_note) || m->name == NULL || gone > NOTE_GOES) {
        return;
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_note_from;
    m->in.closing = gone != 0u ? gone - 1u : UI_NEVER;
    m->foot = foot;
    ui_theme_pages()->field_note(c, m);
}

static int item_kind(u32 pocket)
{
    return pocket == 2u ? UI_GOT_TM : pocket == 4u ? UI_GOT_KEY_ITEM : UI_GOT_ITEM;
}

static void badge_name(int badge, char *out, int cap)
{
    const char *t = ui_game_text(2, 187, 88u + 3u * (u32)badge);
    int n = 0;

    while (t != NULL && t[n] != '\0' && t[n] != '\n' && t[n] != '\r' && n < cap - 1) {
        out[n] = t[n];
        n++;
    }
    out[n] = '\0';
}

static int badge_card(EidosUiCtx *c, int text_up)
{
    int cw = c->canvas->w, ch = c->canvas->h, w;
    char name[48];
    const char *pocket = ui_tr("BADGE");

    if (g_badge_card == 0) {
        return 0;
    }
    if (!text_up) {
        /* gone with its message, or never up after a while */
        if (g_badge_card_text || ++g_badge_card_age > 300u) {
            g_badge_card = 0;
        }
        return 0;
    }
    g_badge_card_text = 1;
    badge_name(g_badge_card - 1, name, (int)sizeof name);
    if (note_want(UI_GOT_BADGE, ui_badge_image(g_badge_card - 1), name, pocket, 1, 0)) {
        return 1;
    }
    w = item_card_width(name, pocket);
    item_card_draw(c, (cw - w) / 2, ITEM_CARD_Y(ch), w, ui_badge_image(g_badge_card - 1), name, pocket);
    return 1;
}

void field_item_card(EidosUiCtx *c, const FieldNow *f, int text_up)
{
    u32 serial = 0, item, count = 1;
    int cw = c->canvas->w, ch = c->canvas->h, w, x, y;
    const UiImage *ic;
    const char *pocket;

    g_field_item_card_drawn = 0;
    if (badge_card(c, text_up)) {
        g_field_item_card_drawn = 1;
        return;
    }
    if (bw_ui_item_last == NULL) {
        return;
    }
    item = bw_ui_item_last(&count, &serial);
    /* the item's message is the one that opens soon after the item went
     * into the Bag (the script prints it next) */
    if (serial != g_item_seen) {
        g_item_seen = serial;
        g_item_age = 0;
        g_item_show = text_up;
    } else if (g_item_age < 100000u) {
        g_item_age++;
    }
    if (text_up && !g_item_text) {
        g_item_show = g_item_age < 240u;
    }
    g_item_text = text_up;
    if (!text_up || !g_item_show || item == 0 || item > 0x400) {
        return;
    }
    if (g_item_card.serial != serial) {
        g_item_card.serial = serial;
        g_item_card.item = item;
        g_item_card.ready = 0;
        g_item_card.fm = f->fm;
        if (!eidos_ui_game_call(item_card_make, &g_item_card)) {
            g_item_card.serial = 0;
            return;
        }
    }
    if (!g_item_card.ready || field_item_show_active()) {
        return;                 /* (the showcase draws the card it forms) */
    }
    pocket = g_item_card.pocket < 5 ? ui_game_text(2, 0x37, g_item_card.pocket) : "";
    ic = ui_item_icon((u16)item);
    if (note_want(item_kind(g_item_card.pocket), ic, g_item_card.name, pocket, count, 0)) {
        g_field_item_card_drawn = 1;
        return;
    }
    w = item_card_width(g_item_card.name, pocket);
    x = (cw - w) / 2;
    y = ITEM_CARD_Y(ch);
    item_card_draw(c, x, y, w, ic, g_item_card.name, pocket);
    g_field_item_card_drawn = 1;
}

/*
 * The key-item showcase (engine/ui/field_item_show.c): the game's cut-in for a
 * key item (ov021 FLD3D_CI, the flash and the item spinning out of a glow
 * during the jingle) is drawn on the DS screen alone, which the one-screen
 * world does not show.  While it runs, the world holds its last wide
 * picture (the game froze its own screen the same way) and the interface
 * plays its own version, which ends as the item card.  The cut-in tells
 * the port its item (bw_ui_cutin_item, stubs/ov/patch_ov021_fld_wipe_3dobj.c);
 * the item card takes over once the "obtained" message opens.
 */

extern u32 bw_ui_cutin_last(u32 *serial) WEAK;
extern int ov021_FLD3D_CI_EventMain(void *event, int *state, void *work) WEAK;

typedef struct ItemShow {
    u32 serial;             /* the cut-in it is for                         */
    int on;
    int t;                  /* frames since the cut-in began                */
    u32 start, end;         /* the game frames it began and ended at        */
    int ended;              /* frames since it ended, 0 while it runs       */
    ItemCard card;          /* the name and pocket, read on the game thread */
    int badge;              /* 1 + the badge (0 Trio .. 7 Legend) of the
                               game's badge cut-in running, else 0          */
} ItemShow;

static ItemShow g_show;

/* The showcase is up (the field asks for the DS text scale then too, so
 * the card it ends as is the size of the one over the message). */
int field_item_show_active(void)
{
    return g_show.on;
}

/* The game's cut-in event when it is running (it, or a task it pushed), or
 * NULL (struct GameEvent: parent, func, seq, work). */
static const u8 *cutin_event(const FieldNow *f)
{
    const u8 *ev;
    int i;

    if (GAMESYSTEM_GetEvent == NULL || ov021_FLD3D_CI_EventMain == NULL || f->gs == NULL) {
        return NULL;
    }
    ev = (const u8 *)GAMESYSTEM_GetEvent(f->gs);
    for (i = 0; i < 4 && ev != NULL; i++) {
        if (*(void *const *)(ev + sizeof(void *)) == (void *)ov021_FLD3D_CI_EventMain) {
            return ev;
        }
        ev = *(const u8 *const *)ev;
    }
    return NULL;
}

static int cutin_running(const FieldNow *f)
{
    return cutin_event(f) != NULL;
}

/*
 * The field moves' cut-in (Cut, Strength, Surf and the others: ov021
 * FLD3D_CI sequence 3, FLD3D_CI_StartPokemonSequence) in the interface's
 * style.  The game's: a white flash, then a cyan band across the middle of
 * its screen with speed streaks, the Pokemon crossing it from the right
 * edge to the left, the band closing (about 90 frames).  On one screen the
 * band crosses the whole window, the Pokemon is its animated front picture,
 * and the world holds its last wide picture under it, as for the key
 * items.  The cut-in's state is the game's own (Fld3dCi, FieldMap.fld3dCi:
 * sequenceId +0x66, the Pokemon's species +0x9C, form +0xA0, shininess
 * +0xA8, ov021/fld3d_ci_types.h).
 */

extern void *ov021_FIELDMAP_GetFld3dCi(void *fieldMap) WEAK;

#define MS_SEQ_POKEMON 3

static struct {
    int on;
    u32 start;              /* the game frame the cut-in began at           */
    int species, form, gender, shiny;
} g_mon_show;

/* The running cut-in's sequence id, -1 when none. */
static int cutin_sequence(const FieldNow *f, const u8 **ci_out)
{
    const u8 *ci;

    if (!cutin_running(f) || ov021_FIELDMAP_GetFld3dCi == NULL || f->fm == NULL) {
        return -1;
    }
    ci = (const u8 *)ov021_FIELDMAP_GetFld3dCi(f->fm);
    if (ci == NULL) {
        return -1;
    }
    if (ci_out != NULL) {
        *ci_out = ci;
    }
    return (int)rd16(ci, 0x66);
}

/* One frame: 1 while the cut-in holds the world. */
int field_mon_show(EidosUiCtx *c, const FieldNow *f)
{
    const u8 *ci = NULL;
    int seq = cutin_sequence(f, &ci);
    int cw = c->canvas->w, ch = c->canvas->h;
    u32 now = bw_input_frame_number();
    int t, bh, by, i;
    float open;

    if (seq != MS_SEQ_POKEMON) {
        g_mon_show.on = 0;
        return 0;
    }
    if (!g_mon_show.on) {
        g_mon_show.on = 1;
        g_mon_show.start = now;
        g_mon_show.species = (int)rd32(ci, 0x9C);
        g_mon_show.form = (int)rd32(ci, 0xA0);
        g_mon_show.gender = (int)rd32(ci, 0xA4);
        g_mon_show.shiny = rd32(ci, 0xA8) != 0;
    }
    t = (int)(now - g_mon_show.start);

    /* the flash (the game's, frames 6 to 26) */
    if (t < 28) {
        int a = t < 6 ? t * 255 / 6 : t < 20 ? 255 : (28 - t) * 255 / 8;

        ui_fill(c, 0, 0, cw, ch, UI_WHITE, a < 0 ? 0 : a);
        if (t < 20) {
            return 1;
        }
    }
    /* the band: opens from 26, closes from 86 */
    open = t < 26 ? 0.f : t < 32 ? (float)(t - 26) / 6.f : t < 86 ? 1.f : t < 94 ? (float)(94 - t) / 8.f : 0.f;
    if (open <= 0.f) {
        return 1;
    }
    bh = (int)((float)ch * 0.40f * open);
    by = ch / 2 - bh / 2;
    for (i = 0; i < bh; i++) {
        /* cyan, lighter towards the middle */
        float d = bh > 1 ? fabsf((float)i / (float)(bh - 1) * 2.f - 1.f) : 0.f;
        int r = (int)(0x9A - 0x8A * d), g = (int)(0xEE - 0x40 * d), b = (int)(0xFF - 0x10 * d);

        ui_fill(c, 0, by + i, cw, 1, (u32)(r << 16 | g << 8 | b), 235);
    }
    ui_fill(c, 0, by, cw, 2, UI_WHITE, 220);
    ui_fill(c, 0, by + bh - 2, cw, 2, UI_WHITE, 220);
    /* speed streaks, racing left */
    for (i = 0; i < 14 && bh > 12; i++) {
        u32 h = (u32)i * 2654435761u;
        int len = cw / 10 + (int)(h >> 26) * cw / 160;
        int sy = by + 4 + (int)((h >> 8) % (u32)(bh - 8));
        int speed = cw / 24 + (int)((h >> 20) & 15);
        int sx = cw - (int)(((u32)t * (u32)speed + (h >> 4)) % (u32)(cw + len));

        ui_fill(c, sx, sy, len, 2, UI_WHITE, 170);
    }
    /* the Pokemon, crossing at a steady pace (the game's: the right edge at
     * 30, the left by 88) */
    if (t >= 28 && t < 90 && g_mon_show.species > 0) {
        int size = (int)((float)ch * 0.40f * 0.9f);
        float k = (float)(t - 28) / 60.f;
        int mx = (int)((float)cw - k * (float)(cw + size)) ;
        int my = ch / 2 - size / 2;

        ui_mon_front_form_draw(c, (u16)g_mon_show.species, (u8)g_mon_show.form, g_mon_show.gender, g_mon_show.shiny, now, mx, my, size, size);
    }
    return 1;
}

/* One frame: 1 while the showcase holds the world (the caller keeps the
 * world's last wide picture and leaves the game's capture out). */
int field_item_show(EidosUiCtx *c, const FieldNow *f)
{
    u32 serial = 0, item;
    int cw = c->canvas->w, ch = c->canvas->h, w, cx, cy;
    float s, ox, oy, fr;
    u32 now;
    const char *pocket;

    if (bw_ui_cutin_last == NULL) {
        return 0;
    }
    item = bw_ui_cutin_last(&serial);
    if (serial != g_show.serial) {
        /* a new cut-in: its name and its pocket, read by the game's thread */
        g_show.serial = serial;
        g_show.on = item != 0 && item <= 0x400;
        g_show.t = 0;
        g_show.ended = 0;
        g_show.badge = 0;
        g_show.card.item = item;
        g_show.card.ready = 0;
        g_show.card.fm = f->fm;
        if (g_show.on && !eidos_ui_game_call(item_card_make, &g_show.card)) {
            g_show.on = 0;
        }
    }
    if (!g_show.on) {
        /* a badge's cut-in is the game's own (the badge case, field_cutin_other):
         * its card stands over the badge's message once the cut-in ends */
        int seq = cutin_sequence(f, NULL), b = badge_of_sequence(seq);

        if (b >= 0 && ui_badge_image(b) != NULL) {
            g_show.badge = b + 1;
            g_badge_card = 0;
        } else if (seq < 0 && g_show.badge > 0) {
            g_badge_card = g_show.badge;
            g_badge_card_text = 0;
            g_badge_card_age = 0;
            g_show.badge = 0;
        }
    }
    if (!g_show.on) {
        return 0;
    }
    /* the game's own frames, so the showcase keeps the game's time at any
     * speed: t since the cut-in began, ended since it ended */
    now = bw_input_frame_number();
    if (g_show.t == 0 && g_show.ended == 0) {
        g_show.start = now;
    }
    g_show.t = (int)(now - g_show.start) + 1;
    if (g_show.ended == 0 && !cutin_running(f) && g_show.t > 10) {
        g_show.end = now;
        g_show.ended = 1;
    } else if (g_show.ended > 0) {
        g_show.ended = (int)(now - g_show.end) + 1;
    }
    if (!g_show.card.ready) {
        return 1;
    }
    if (UI_THEME_PAGE(field_note)) {
        /* from the game's flash until its message is up, which has the card from then on */
        if (g_show.t > 7) {
            (void)note_want(item_kind(g_show.card.pocket), ui_item_icon((u16)g_show.card.item), g_show.card.name,
                            g_show.card.pocket < 5 ? ui_game_text(2, 0x37, g_show.card.pocket) : "", 1, 1);
        }
        if (g_show.ended > 0 && (g_item_text || g_show.ended > 30)) {
            g_show.on = 0;
        }
        return 1;
    }
    /* the mock-up's frame: the game's flash comes 7 frames into the
     * cut-in; the entrance plays up to the hold, which lasts as long as
     * the cut-in does; once it ends (the message opens two frames later)
     * the item goes down into the card over 30 frames, so the card forms
     * as the message opens, never before it */
    fr = (float)(g_show.t - 7) * 146.f / 161.f;
    if (fr > ITEM_SHOW_HOLD) {
        fr = ITEM_SHOW_HOLD;
    }
    if (g_show.ended > 0) {
        fr = ITEM_SHOW_HOLD + (float)g_show.ended * (ITEM_SHOW_END - ITEM_SHOW_HOLD) / 30.f;
    }
    if (fr >= ITEM_SHOW_END || g_show.ended > 90) {
        /* the card is whole: drawn this frame once more (field_item_card ran
         * already, held back), and the "obtained" message's card has it
         * from the next, at the same place */
        fr = ITEM_SHOW_END;
        g_show.on = 0;
    }
    if (fr < 0.f) {
        return 1;
    }
    field_world_place(c, &s, &ox, &oy);
    /* the middle of the DS screen, where the game's own cut-in shows the
     * item */
    cx = (int)(ox + 128.f * s);
    cy = (int)(oy + 96.f * s);
    pocket = g_show.card.pocket < 5 ? ui_game_text(2, 0x37, g_show.card.pocket) : "";
    w = item_card_width(g_show.card.name, pocket);
    item_show_draw(c, fr, (float)(g_show.t - 7) * 146.f / 161.f, cx, cy, (cw - w) / 2, ITEM_CARD_Y(ch), w,
                   ui_item_icon((u16)g_show.card.item), g_show.card.name, pocket);
    return 1;
}

/*
 * The game's other cut-ins (ov021 FLD3D_CI: a trainer's VS banner before a
 * story battle, a Pokemon's cut-in for a field move): the game draws them
 * with its 3D over a capture of its screen.  The one-screen world showed
 * the capture's still picture and left them out.  While one runs, the world
 * is live with the game's 2D, so the cut-in's 3D shows (the GPU draws it at
 * the window's size: the VS banner crosses the whole window), and beyond the
 * DS screen, where the game has only its backdrop colour, the field's kept
 * wide picture shows instead (held_backdrop).
 */
int field_cutin_other(const FieldNow *f)
{
    return !g_show.on && !g_mon_show.on && cutin_running(f);
}

void field_cutin_view(EidosUiView *view, const FieldNow *f, int cw, int ch)
{
    /* The game's own steps (FLD3D_CI_EventMain's state, the event's seq):
     * 0 fades the field to white, 2 and 3 capture the screen, 4 loads the
     * sequence and halves the capture's colours when the sequence says so
     * (Fld3dCiEventWork.seq.darkenScreen, at +0x34 of the event's work),
     * 5 fades in, 7 plays, 8 ends the sequence and draws the field again.
     * A step's number is the one the game runs next. */
    const u8 *ev = cutin_event(f);
    u32 step = ev != NULL ? rd32(ev, 2 * sizeof(void *)) : 0;
    const u8 *work = ev != NULL ? rdp(ev, 2 * sizeof(void *) + 4) : NULL;
    /* The DS screen's width over the window's: a 16:9 window shows the
     * banner as the DS does, edge to edge.  Not past that (on a wider
     * window the banner's top would leave the window), and no bigger on a
     * window taller than the DS screen (there the DS picture already fills
     * the width; a bigger one cut both trainers off). */
    float zc = (cw > 0 && ch > 0) ? (float)((double)cw / (double)ch / (4.0 / 3.0)) : 1.0f;
    if (zc < 1.0f) {
        zc = 1.0f;
    } else if (zc > 4.0f / 3.0f) {
        zc = 4.0f / 3.0f;
    }
    /* a badge's case at the DS screen's own size: the game frames it to
     * fill its screen top to bottom (its right end already beyond it), so
     * a bigger one lost the badges' top and bottom */
    if (badge_of_sequence(cutin_sequence(f, NULL)) >= 0) {
        zc = 1.0f;
    }
    /* the bigger picture from the capture on: the screen is white then, so
     * the field is not seen to change size (it did, for the frames of the
     * fade, and that bigger field was then kept as the picture behind);
     * and no longer once the game draws the field again */
    if (step >= 2u && step <= 8u) {
        view->zoom = zc;
    }
    view->hide_2d = 0;
    view->cap_mix = 0;
    view->stretch = 0;
    view->hold_world = 0;
    /* the kept picture as the game shows its capture: halved (1) once the
     * game has darkened it, as it is (2) before that and for a sequence
     * that does not darken */
    view->held_backdrop = (step >= 5u && work != NULL && rd32(work, 0x34) != 0u) ? 1 : 2;
    /* Steps 9 and 10 restore the field's display (FLD3D_CI_DisplayRestoreTask
     * puts back the field's BG mode; step 10, once it is done, gives BG2 its
     * text layout again and frees the capture): until then BG2 still holds
     * the capture, which showed as a darkened DS screen for a frame or two
     * once the mode was back.  The game's 2D is the capture's alone there, so
     * it is left out, as capture_bg_shown does for a capture layer. */
    if (step == 9u || step == 10u) {
        view->hide_2d = 1;
    }
}

/*
 * The registered-items shortcut (Y; ov010 EVENT_SHORTCUT_MENU_MainEvent at
 * its waiting steps 3 and 4; its work's +0x0C is the ShortcutMenu of
 * ov021/shortcut_menu.c: list +0x04, window +0x08), or NULL.
 */
