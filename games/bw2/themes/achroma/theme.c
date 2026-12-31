/*
 * games/bw2/themes/achroma/theme.c -- the theme's table: its colours and the
 * pages it draws.
 */
#include "achroma.h"

#define CARD_WHITE { 0xA0A0A0u, 0x101010u, 0x808080u, 0x303030u, 0x202020u, 0x404040u, 0x202020u, 0x404040u }
#define CARD_BLACK { 0x303030u, 0x101010u, 0xC8C8C8u, 0x303030u, 0x202020u, 0x404040u, 0x202020u, 0x404040u }
#define LIGHT_PAPER { 0xF0F0E8u, 0xE4E4DCu, 0xD8D8D0u }, { 0xD8D8D0u, 0xCCCCC4u, 0xC0C0B8u }, 0xA0A0A0u, 0x202020u, 0xB8B8B0u

const AcPaper ac_paper = { LIGHT_PAPER, CARD_WHITE };
/* by the look: Black 2, White 2 */
const AcPaper ac_paper_menu[2] = {
    { { 0x484848u, 0x404040u, 0x383838u }, { 0x383838u, 0x303030u, 0x282828u }, 0x707070u, 0xF8F8F8u, 0x101010u, CARD_BLACK },
    { LIGHT_PAPER, CARD_WHITE },
};

const AcPaper ac_paper_save[2] = {
    { { 0x282828u, 0x242424u, 0x202020u }, { 0x383838u, 0x303030u, 0x282828u }, 0xA0A0A0u, 0xF8F8F8u, 0x101010u, CARD_WHITE },
    { LIGHT_PAPER, CARD_WHITE },
};

static void page_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent)
{
    ac_hints(c, in, h, accent, in->look == AC_LOOK_WHITE2);
}

const UiThemePages ui_pages_achroma = {
    .hints = page_hints,
    .exact_arrows = 1,
    .field_bar = ac_field_bar,
    .field_menu = ac_field_menu,
    .field_talk = ac_field_talk,
    .field_list = ac_field_list,
    .save = ac_save,
    .options = ac_options,
    .party = ac_party,
    .summary = ac_summary,
    .bag = ac_bag,
    .shop = ac_shop,
    .townmap = ac_townmap,
    .card = ac_card_page,
    .title_menu = ac_title_page,
    .saves = ac_saves_page,
    .title_start = ac_title_start,
    .settings = ac_settings,
    .battle = ac_battle,
    .battle_bag = ac_battle,
    .battle_party = ac_battle,
    .name = ac_name,
    .dex = ac_dex,
    .pc = ac_pc,
    .cgear = ac_cgear,
    .habitat = ac_habitat,
    .moves = ac_moves,
    .badges = ac_badges,
    .medals = ac_medals,
    .rally = ac_rally,
    .field_note = ac_field_note,
    .begin = ac_begin,
    .first = ac_first,
    .dress = ac_dress,
    .help = ac_help,
    .manual = ac_manual,
    .ask = ac_ask,
    .keyboard = 1,
    .tag_log = ac_taglog,
    .wireless = ac_wireless,
    .online = ac_online,
    .hall = ac_hall,
    .mail = ac_mail,
    .diploma = ac_diploma,
    .together = ac_together,
    .look = ac_look,
    .play_list = ac_play_list,
    .play_options = ac_play_options,
    .joining = ac_joining,
    .lobby = ac_lobby,
    .gift = ac_gift,
    .album = ac_album,
    .trade = ac_trade,
    .unova = ac_unova,
    .words = ac_words,
};
