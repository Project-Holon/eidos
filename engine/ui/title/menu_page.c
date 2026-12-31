/*
 * engine/ui/title/menu_page.c -- the title menu as a page a theme draws
 * (engine/ui/pages/title.h).  menu.c reads the game's rows and moves the
 * cursor; what stands on the page and what a click does is here.
 */

#include "title.h"
#include "../theme_pages.h"
#include "port.h"

extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flag) TT_WEAK;
extern const char *bw_mp_version(void) TT_WEAK;
extern int eidos_title_scene_live(void) TT_WEAK;
extern const char *bw_update_available(void) TT_WEAK;
extern u32 bw_data_generation(void) TT_WEAK;

#define ACT_A 0
/* an egg's picture; the one Manaphy comes from has its own */
#define EGG_ICON(species) ((species) == 490 ? 651 : 650)
#define PLACE_TEXTS 0x59
#define ZONE_BYTES 0x30
#define ZONE_NAME  0x1A             /* ZoneHeader.placeNameId: ten bits */

/* The words of the two versions (names, the same in every language). */
#define NAME_BLACK "BLACK"
#define NAME_WHITE "WHITE"

static UiTitlePage g_page;

int title_menu_page_list(void)
{
    return g_page.one_list;
}

/* The title's 3D scene goes on behind the menu. */
int title_scene_behind(void)
{
    return eidos_title_scene_live != NULL && eidos_title_scene_live();
}

int title_has_scene(void)
{
    return eidos_title_scene_live != NULL;
}

#define SCENE_DIM 110           /* the letters and the thin lines over it can be read, the scene still seen */

int title_dim(int floor)
{
    return title_has_scene() ? SCENE_DIM : floor;
}

/* The zone's place name, by its header in the game's files: the game's own table is loaded only while the field
 * runs.  The first of the game's two worlds (0x70, 0x71) has a name for each version. */
const char *title_place_name(int zone, int white)
{
    static char out[96];
    static int had = -2;
    static u32 gen;
    const u32 now = bw_data_generation != NULL ? bw_data_generation() : 0u;
    BwArcFile arc;
    long size;
    u8 *all;

    if (zone == had && gen == now) {
        return out;
    }
    had = zone;
    gen = now;
    out[0] = '\0';
    if (zone < 0 || bw_arc_open(&arc, "a/0/1/2") != 0) {
        return out;
    }
    size = bw_arc_member_size(&arc, 0);
    all = size >= (zone + 1) * ZONE_BYTES ? (u8 *)malloc((size_t)size) : NULL;
    if (all != NULL && bw_arc_read_member(&arc, 0, all, (u32)size) == size) {
        u32 id = rd16(all, (u32)zone * ZONE_BYTES + ZONE_NAME) & 0x3FFu;

        if (id == 0x70u || id == 0x71u) {
            id = white ? 0x71u : 0x70u;
        }
        (void)ui_bank_text(2, PLACE_TEXTS, id, out, (int)sizeof out, UI_TEXT_LINES, NULL);
    }
    free(all);
    bw_arc_close(&arc);
    return out;
}

/* The game's logo, cut to its picture. */
static const UiImage *logo_picture(void)
{
    static UiImage im;
    static u8 *px;
    static u32 gen;
    int x0, y0, x1, y1, y;

    title_logo_load();
    if (g_title_logo_have != 1) {
        return NULL;
    }
    if (px != NULL && gen == eidos_ui_data_generation()) {
        return &im;
    }
    if (!title_logo_bounds(&x0, &y0, &x1, &y1)
        || (px == NULL && (px = (u8 *)malloc(LOGO_BYTES)) == NULL)) {
        return NULL;
    }
    gen = eidos_ui_data_generation();
    im.w = x1 - x0;
    im.h = y1 - y0;
    im.rgba = px;
    for (y = 0; y < im.h; y++) {
        memcpy(px + (size_t)y * (size_t)im.w * 4u, g_title_logo_px + ((size_t)(y0 + y) * LOGO_W + (size_t)x0) * 4u,
               (size_t)im.w * 4u);
    }
    return &im;
}

static int row_kind(int kind, const char *label)
{
    switch (kind) {
    case 1: return UI_TITLE_NEW;
    case 2: return UI_TITLE_GIFT;
    case 3: return UI_TITLE_COMPETITION;
    case 4: return UI_TITLE_GAME_SYNC;
    case 5: return strcmp(label, ui_tr("SETTINGS")) == 0 ? UI_TITLE_SETTINGS : UI_TITLE_WFC;
    case 6: return strcmp(label, ui_tr("MULTIPLAYER")) == 0 ? UI_TITLE_MULTIPLAYER : UI_TITLE_MIC;
    case 7: return UI_TITLE_RELOCATOR;
    default: return UI_TITLE_LINK;
    }
}

static void read_card(UiTitleCard *d, const TitleMenuNow *now)
{
    static char time[16], seen[8], badges[8], saved[96], date[40];
    const SaveInfo *s = now->info;
    AvatarLook plain;
    int i;

    d->there = now->card >= 0 && s != NULL && s->ok;
    d->none = now->card >= 0 ? "" : ui_tr("NO SAVES");
    d->label = ui_tr("CONTINUE");
    d->time_label = ui_tr("TIME");
    d->seen_label = ui_tr("SEEN");
    d->badges_label = ui_tr("BADGES");
    d->name = d->place = d->time = d->seen = d->badges = d->saved = d->date = "";
    d->figure = d->player = NULL;
    d->n_mon = d->n_badge = d->n_key = 0;
    d->keys_label = "";
    d->save = d->n_save = 1;
    if (!d->there) {
        return;
    }
    d->name = s->name;
    d->place = title_place_name(s->zone, tt_white());
    snprintf(time, sizeof time, "%d:%02d", s->hours, s->minutes);
    d->time = time;
    snprintf(seen, sizeof seen, "%d", s->seen);
    d->seen = s->seen_on ? seen : "";
    snprintf(badges, sizeof badges, "%d", s->badges);
    d->badges = badges;
    d->n_badge = ui_clamp(s->badges, 0, UI_TITLE_BADGES);
    if (s->saved[0] != 0) {
        snprintf(saved, sizeof saved, ui_trf("Last saved: %u/%u/20%02u  %02u:%02u"), 
                 ui_date_first((unsigned)s->saved[0], (unsigned)s->saved[1]),
                 ui_date_second((unsigned)s->saved[0], (unsigned)s->saved[1]), (unsigned)s->saved[2], (unsigned)s->saved[3], (unsigned)s->saved[4]);
        ui_date(date, sizeof date, 2000u + (unsigned)s->saved[2], (unsigned)s->saved[0], (unsigned)s->saved[1], 0);
        snprintf(date + strlen(date), sizeof date - strlen(date), "  %02u:%02u", (unsigned)s->saved[3],
                 (unsigned)s->saved[4]);
        d->saved = saved;
        d->date = date;
    }
    if (title_key_name != NULL) {
        d->keys_label = title_key_name(-1);
        for (i = 0; i < s->nkey && i < UI_TITLE_KEYS; i++) {
            d->key[i].kind = s->key[i];
            d->key[i].name = title_key_name(s->key[i]);
            d->n_key++;
        }
    }
    memset(&plain, 0, sizeof plain);    /* (a plain save's trainer: the game's own colours) */
    plain.body = (u8)(s->sex == 1);
    d->figure = ui_overworld_look(&plain, 0, d->lit ? ((int)(now->in->frame / 7) & 3) : -1);
    d->player = menu_player_picture != NULL ? menu_player_picture(s->sex) : NULL;
    for (i = 0; i < s->nmon; i++) {
        UiPageMon *p = &d->mon[d->n_mon++];

        p->name = "";
        p->species = s->mon[i].species;
        p->form = s->mon[i].form;
        p->gender = s->mon[i].gender;
        p->egg = s->mon[i].egg;
        p->status = UI_NO_VALUE;
        p->icon = p->egg ? ui_mon_icon(EGG_ICON(p->species), 0, 2, 0) : ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 0);
        p->icon2 = p->egg ? ui_mon_icon(EGG_ICON(p->species), 0, 2, 1) : ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 1);
    }
    if (now->slots > 1 && sscanf(now->slot, "< %d/%d >", &d->save, &d->n_save) != 2) {
        d->save = d->n_save = 1;
    }
}

static void read_rows(UiTitlePage *m, const TitleMenuNow *now)
{
    int i;

    m->n_row = 0;
    for (i = 0; i < now->n && m->n_row < UI_TITLE_ROWS; i++) {
        if (i != now->card) {
            m->row[m->n_row].label = title_menu_label(now->kinds[i]);
            m->row[m->n_row].kind = row_kind(now->kinds[i], m->row[m->n_row].label);
            m->n_row++;
        }
    }
}

/* The game's row of a row of the page. */
static int game_row(const TitleMenuNow *now, int row)
{
    return now->card >= 0 && row >= now->card ? row + 1 : row;
}

static void read_chips(UiTitlePage *m, const TitleMenuNow *now)
{
    static char mods[32], saves[8];
    static const char *const label[UI_TITLE_CHIPS] = { "Style", "Version", "Mods", "Saves", "Update" };
    static const char *const key[UI_TITLE_CHIPS] = { "SELECT", "X", "Y", "R", "L" };
    u32 listed[MODS_MAX];
    int i, on = 0;

    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        m->chip[i].label = ui_tr(label[i]);
        m->chip[i].key = key[i];
        m->chip[i].value = "";
        m->chip[i].lit = (ui_spot_hit(&m->chip[i].spot) & EIDOS_UI_HOVER) != 0;
    }
    m->chip[UI_TITLE_STYLE].shown = 1;
    m->chip[UI_TITLE_STYLE].value = ui_theme_active()->name;
    m->chip[UI_TITLE_VERSION].shown = ver_on();
    m->chip[UI_TITLE_VERSION].value = m->version;
    m->chip[UI_TITLE_MODS].shown = mods_on();
    if (m->chip[UI_TITLE_MODS].shown) {
        (void)title_mods_listed(listed, &on);
        snprintf(mods, sizeof mods, ui_trf("%d on"), on);
        m->chip[UI_TITLE_MODS].value = mods;
    }
    m->chip[UI_TITLE_SAVES].shown = saves_on();
    snprintf(saves, sizeof saves, "%d", now->card >= 0 ? now->slots : 0);
    m->chip[UI_TITLE_SAVES].value = saves;
    m->chip[UI_TITLE_UPDATE].shown = title_upd_on();
    if (m->chip[UI_TITLE_UPDATE].shown && bw_update_available != NULL && bw_update_available() != NULL) {
        m->chip[UI_TITLE_UPDATE].value = bw_update_available();
    }
}

static void add_hint(UiPageHints *h, const char *key, const char *what)
{
    if (h->n < UI_PAGE_HINTS) {
        h->hint[h->n].key = key;
        h->hint[h->n].what = what;
        h->hint[h->n++].off = 0;
    }
}

static void read_hints(UiTitlePage *m, const TitleMenuNow *now)
{
    const int quit = now->still ? title_quit_on() : title_quit_keys(now->in, now->state);
    int i;

    m->hints.n = 0;
    m->hints.right = "";
    if (quit && title_quit_asked()) {
        add_hint(&m->hints, "A", ui_tr("Quit the game?"));
        add_hint(&m->hints, "B", ui_tr("Cancel"));
        return;
    }
    add_hint(&m->hints, "A", ui_tr("Choose"));
    if (m->card.there && m->card.n_save > 1 && (!m->one_list || now->cursor == now->card)) {
        add_hint(&m->hints, m->one_list ? "Left Right" : "Up Down", ui_tr("Save"));
    }
    add_hint(&m->hints, "B", ui_tr("Back"));
    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        if (m->chip[i].shown) {
            add_hint(&m->hints, m->chip[i].key, m->chip[i].label);
        }
    }
    if (quit) {
        add_hint(&m->hints, "START", ui_tr("Quit"));
    }
}

/* A click on one of eidos' buttons, while the menu waits for a choice and no window has just gone. */
static void chip_pressed(int chip)
{
    if (chip == UI_TITLE_STYLE && g_title_style_cool == 0) {
        title_style_show();
        g_title_style_before = title_style_now();
        eidos_ui_sound(0x54C);
        eidos_ui_crossfade();
    } else if (chip == UI_TITLE_VERSION && g_title_ver_cool == 0) {
        title_ver_press();
    } else if (chip == UI_TITLE_MODS && g_title_mods_cool == 0) {
        title_mods_show();
    } else if (chip == UI_TITLE_SAVES && g_title_sv_cool == 0) {
        title_saves_show();
    } else if (chip == UI_TITLE_UPDATE) {
        title_upd_show();
    }
}

static void page_clicks(UiTitlePage *m, const TitleMenuNow *now)
{
    int i;

    if (ui_page_hints_input(&m->hints) >= 0) {
        return;
    }
    if (m->card.there && m->card.n_save > 1) {
        if (ui_spot_hit(&m->card.before) & EIDOS_UI_CLICK) {
            title_request(now->card, ACT_LEFT);
            return;
        }
        if (ui_spot_hit(&m->card.after) & EIDOS_UI_CLICK) {
            title_request(now->card, ACT_RIGHT);
            return;
        }
    }
    if (m->card.there && (ui_spot_hit(&m->card.spot) & EIDOS_UI_CLICK)) {
        title_request(now->card, ACT_A);
        return;
    }
    for (i = 0; i < m->n_row; i++) {
        if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
            title_request(game_row(now, i), ACT_A);
            return;
        }
    }
    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        if (m->chip[i].shown && (ui_spot_hit(&m->chip[i].spot) & EIDOS_UI_CLICK) && now->state == SM_STATE_SELECT
            && eidos_ui_try_state() == 0) {
            chip_pressed(i);
            return;
        }
    }
}

int title_saves_page(EidosUiCtx *c, UiSavesPage *m, const TitleMenuNow *now)
{
    static u32 seen, opened, cur_at;
    static int cur_was;
    static char clock[8];
    const EidosUiFrame *in = now->in;
    int i;

    if (in->frame - seen > 2u) {
        opened = cur_at = in->frame;
        memset(&m->card, 0, sizeof m->card);
        memset(&m->hints, 0, sizeof m->hints);
        for (i = 0; i < UI_SAVES_ROWS; i++) {
            memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
        }
    }
    seen = in->frame;
    if (m->cur != cur_was) {
        cur_was = m->cur;
        cur_at = in->frame;
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    m->cur_age = in->frame - cur_at;
    ui_page_top(&m->top, m->top.title, m->top.right, clock, (int)sizeof clock);
    m->scene = title_scene_behind();
    m->logo = logo_picture();
    m->logo_fine = title_logo_fine();
    m->card.lit = 0;
    read_card(&m->card, now);
    if (!m->card.there) {
        m->card.none = ui_tr("No save yet.");
    }
    m->hints.n = 0;
    m->hints.right = "";
    if (!m->busy) {
        add_hint(&m->hints, "A", ui_tr(m->cur == UI_SAVES_IMPORT ? "Import" : "Export"));
        if (!m->row[UI_SAVES_EXPORT].off) {
            add_hint(&m->hints, "Up Down", ui_tr("Choose"));
        }
        if (m->card.there && m->card.n_save > 1) {
            add_hint(&m->hints, "Left Right", ui_tr("Save"));
        }
        add_hint(&m->hints, "B", ui_tr("Back"));
    }
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        m->row[i].lit = !m->busy && !m->row[i].off && (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_HOVER) != 0;
    }

    ui_theme_pages()->saves(c, m);

    if (m->busy || ui_page_hints_input(&m->hints) >= 0) {
        return 0;
    }
    if (m->card.there && m->card.n_save > 1) {
        if (ui_spot_hit(&m->card.before) & EIDOS_UI_CLICK) {
            return 'L';
        }
        if (ui_spot_hit(&m->card.after) & EIDOS_UI_CLICK) {
            return 'R';
        }
    }
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        if (!m->row[i].off && (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK)) {
            m->cur = i;
            return 'A';
        }
    }
    return 0;
}

void title_menu_page(EidosUiCtx *c, const TitleMenuNow *now)
{
    static u32 seen, opened, cur_at;
    static int cur_was;
    static char clock[8], release[24];
    static struct { int row; u32 at; } press;
    UiTitlePage *m = &g_page;
    const EidosUiFrame *in = now->in;
    int i, x, y, w, cur, over = 0;
    char *plus;

    if (in->frame - seen > 2u || now->still) {
        const int list = m->one_list;

        memset(m, 0, sizeof *m);
        m->one_list = list;             /* (the drawing answers it again below) */
        opened = cur_at = in->frame;
        press.at = 0;
    }
    seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = now->still ? 600u : in->frame - opened;
    m->in.closing = UI_NEVER;
    snprintf(release, sizeof release, "%s", bw_mp_version != NULL ? bw_mp_version() : "");
    if ((plus = strchr(release, '+')) != NULL) {
        *plus = '\0';                   /* (the commit behind it is for the log) */
    }
    ui_page_top(&m->top, "EIDOS", release, clock, (int)sizeof clock);
    m->scene = title_scene_behind() || now->way != NULL;    /* (on the way its last picture stands for it) */
    m->logo = logo_picture();
    m->logo_fine = title_logo_fine();
    m->come = now->way != NULL ? now->way->come : 1.0f;
    title_logo_place(m->in.w, &x, &y, &w);
    m->logo_x = (float)x;
    m->logo_y = (float)y;
    m->logo_dot = m->logo != NULL ? (float)w / (float)m->logo->w : 1.0f;
    m->version = ver_on() ? title_ver_name(eidos_boot_game()) : tt_white() ? NAME_WHITE : NAME_BLACK;

    m->card.lit = m->card.there && (ui_spot_hit(&m->card.spot) & EIDOS_UI_HOVER) != 0;
    read_rows(m, now);
    cur = now->cursor == now->card ? -1 : now->cursor - (now->card >= 0 && now->cursor > now->card ? 1 : 0);
    for (i = 0; i < m->n_row; i++) {
        if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_HOVER) {
            cur = i;                    /* (the chosen one is the game's cursor, until the mouse is over another) */
            over = 1;
        }
    }
    if (m->card.lit) {
        cur = -1;
        over = 1;
    }
    m->cur = cur;
    m->on_card = now->card >= 0 && cur < 0 && (over || now->cursor == now->card);
    if (cur != cur_was) {
        cur_was = cur;
        cur_at = in->frame;
    }
    m->cur_age = now->still ? 600u : in->frame - cur_at;
    if (now->state > SM_STATE_SELECT && press.at == 0) {
        press.at = in->frame;
    } else if (now->state <= SM_STATE_SELECT) {
        press.at = 0;
    }
    m->press_age = press.at != 0 ? in->frame - press.at : UI_NEVER;
    read_card(&m->card, now);
    read_chips(m, now);
    read_hints(m, now);

    ui_theme_pages()->title_menu(c, m);
    if (now->still) {
        seen = in->frame - 3u;          /* (the page itself begins anew) */
        return;
    }
    if (now->way == NULL || !now->way->back) {
        page_clicks(m, now);
    }
}
