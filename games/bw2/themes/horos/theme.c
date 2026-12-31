/*
 * games/bw2/themes/horos/theme.c -- the pages the Horos style draws.
 */
#include "horos.h"

static void options(EidosUiCtx *c, UiOptionsPage *m)
{
    pl_options(c, 0, m);
}

static void title_menu(EidosUiCtx *c, UiTitlePage *m)
{
    pl_title(c, 0, m);
}

static void title_start(EidosUiCtx *c, const UiTitleStart *m)
{
    pl_title_start(c, 0, m);
}

static void saves(EidosUiCtx *c, UiSavesPage *m)
{
    pl_title_saves(c, 0, m);
}

static void ask(EidosUiCtx *c, UiAsk *m)
{
    pl_ask(c, &ho_talk_shape, m);
}

static void badges(EidosUiCtx *c, UiBadgesPage *m)
{
    pl_badges(c, 0, m);
}

static void field_note(EidosUiCtx *c, UiFieldNote *m)
{
    pl_field_note(c, &ho_talk_shape, m);
}

static void begin(EidosUiCtx *c, UiBeginPage *m)
{
    pl_begin(c, &ho_talk_shape, 0, m);
}

static void first(EidosUiCtx *c, UiFirstPage *m)
{
    pl_first(c, &ho_talk_shape, 0, m);
}

static void pc(EidosUiCtx *c, UiPcPage *m)
{
    pl_pc(c, 0, m);
}

static void card(EidosUiCtx *c, UiCardPage *m)
{
    pl_card(c, 0, m);
}

static void habitat(EidosUiCtx *c, UiHabitatPage *m)
{
    pl_habitat(c, 0, m);
}

static void dex(EidosUiCtx *c, UiDexPage *m)
{
    pl_dex(c, &ho_talk_shape, 0, m);
}

static void name_entry(EidosUiCtx *c, UiNamePage *m)
{
    pl_name(c, 0, m);
}

static void townmap(EidosUiCtx *c, UiTownMapPage *m)
{
    pl_townmap(c, 0, m);
}

static void cgear(EidosUiCtx *c, UiCgearMenu *m)
{
    pl_cgear(c, &ho_gear_shape, m);
}

static void dress(EidosUiCtx *c, UiGear2Page *m)
{
    pl_dress(c, 0, m);
}

static void help(EidosUiCtx *c, UiHelpPage *m)
{
    pl_help(c, 0, m);
}

static void battle(EidosUiCtx *c, UiBattle *m)
{
    pl_battle(c, 0, m);
}

static void settings(EidosUiCtx *c, UiSettingsPage *m)
{
    pl_settings(c, 0, m);
}

static void together(EidosUiCtx *c, UiTogetherPage *m)
{
    pl_together(c, 0, m);
}

static void look(EidosUiCtx *c, UiLookPage *m)
{
    pl_look(c, 0, m);
}

static void play_list(EidosUiCtx *c, UiPlayListPage *m)
{
    pl_play_list(c, 0, m);
}

static void play_options(EidosUiCtx *c, UiPlayOptionsPage *m)
{
    pl_play_options(c, 0, m);
}

static void joining(EidosUiCtx *c, UiJoiningPage *m)
{
    pl_joining(c, 0, m);
}

static void lobby(EidosUiCtx *c, UiLobbyPage *m)
{
    pl_lobby(c, &ho_talk_shape, 0, m);
}

static void gift(EidosUiCtx *c, UiGiftPage *m)
{
    pl_gift(c, &ho_talk_shape, 0, m);
}

static void album(EidosUiCtx *c, UiAlbumPage *m)
{
    pl_album(c, &ho_talk_shape, 0, m);
}

static void trade(EidosUiCtx *c, UiTradePage *m)
{
    pl_trade(c, &ho_talk_shape, 0, m);
}

static void words(EidosUiCtx *c, UiWordsPage *m)
{
    pl_chat(c, 0, m);
}

static void unova(EidosUiCtx *c, UiUnovaPage *m)
{
    pl_unova(c, &ho_talk_shape, 0, m);
}

const UiThemePages ui_pages_horos = {
    .hints = pl_hints,
    .field_bar = pl_field_bar,
    .field_menu = ho_field_menu,
    .field_talk = ho_field_talk,
    .field_list = ho_field_list,
    .save = ho_save,
    .options = options,
    .title_menu = title_menu,
    .saves = saves,
    .title_start = title_start,
    .ask = ask,
    .keyboard = 1,
    .exact_arrows = 1,
    .empty_ribbons = 1,
    .title_dx = -56,
    .settings = settings,
    .party = ho_party,
    .summary = ho_summary,
    .bag = ho_bag,
    .moves = ho_moves,
    .medals = ho_medals,
    .rally = ho_rally,
    .badges = badges,
    .field_note = field_note,
    .begin = begin,
    .first = first,
    .pc = pc,
    .card = card,
    .habitat = habitat,
    .together = together,
    .look = look,
    .play_list = play_list,
    .play_options = play_options,
    .joining = joining,
    .lobby = lobby,
    .gift = gift,
    .album = album,
    .trade = trade,
    .unova = unova,
    .words = words,
    .dex = dex,
    .name = name_entry,
    .townmap = townmap,
    .cgear = cgear,
    .cgear_fine = 1,
    .dress = dress,
    .help = help,
    .battle = battle,
    .battle_bag = battle,
    .battle_party = battle,
    .shop = ho_shop,
};
