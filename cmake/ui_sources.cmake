# cmake/ui_sources.cmake -- the interface's screens that take several files.

set(_ui ${CMAKE_CURRENT_SOURCE_DIR}/engine/ui)

# the pages Harmonia and Plasma draw whole (engine/ui/theme_pages.h): they go wherever the two themes go
set(EIDOS_BW_PAGES
    ${_ui}/pages/bag_art.c
    ${_ui}/pages/bw_bag.c
    ${_ui}/pages/bw_gear_apps.c
    ${_ui}/pages/bw_tag_log.c
    ${_ui}/pages/bw_diploma.c
    ${_ui}/pages/bw_hall.c
    ${_ui}/pages/bw_trade.c
    ${_ui}/pages/bw_multiplayer.c
    ${_ui}/pages/bw_gift.c
    ${_ui}/pages/bw_words.c
    ${_ui}/pages/bw_manual.c
    ${_ui}/pages/bw_battle.c
    ${_ui}/pages/bw_mail.c
    ${_ui}/pages/bw_moves.c
    ${_ui}/pages/bw_name.c
    ${_ui}/pages/bw_parts.c
    ${_ui}/pages/bw_save.c
    ${_ui}/pages/bw_settings.c
    ${_ui}/pages/bw_summary.c
    ${_ui}/pages/harmonia.c
    ${_ui}/pages/harmonia_card.c
    ${_ui}/pages/harmonia_cgear.c
    ${_ui}/pages/harmonia_pc.c
    ${_ui}/pages/plasma.c
    ${_ui}/pages/plasma_card.c
    ${_ui}/pages/plasma_cgear.c
    ${_ui}/pages/plasma_pc.c
    ${_ui}/pages/townmap.c)

# the game's menus, one file a screen (engine/ui/menus/menus.h)
set(EIDOS_MENU_SOURCES
    ${_ui}/menus/card.c
    ${_ui}/menus/card_page.c
    ${_ui}/menus/badges_page.c
    ${_ui}/menus/card_change.c
    ${_ui}/menus/card_sign.c
    ${_ui}/menus/catch.c
    ${_ui}/menus/cgear_help.c
    ${_ui}/menus/common.c
    ${_ui}/menus/demo3d.c
    ${_ui}/menus/egg.c
    ${_ui}/menus/ending.c
    ${_ui}/menus/entree.c
    ${_ui}/menus/hall.c
    ${_ui}/menus/in_window.c
    ${_ui}/menus/geonet.c
    ${_ui}/menus/link_trade.c
    ${_ui}/menus/link_trade_page.c
    ${_ui}/menus/oekaki.c
    ${_ui}/menus/online.c
    ${_ui}/menus/options.c
    ${_ui}/menus/recipes.c
    ${_ui}/menus/relearn.c
    ${_ui}/menus/relearn_page.c
    ${_ui}/menus/save.c
    ${_ui}/menus/spin_trade.c
    ${_ui}/menus/survey.c
    ${_ui}/menus/taglog.c
    ${_ui}/menus/diploma.c
    ${_ui}/menus/manual.c
    ${_ui}/menus/mail.c
    ${_ui}/menus/townmap.c
    ${_ui}/menus/townmap_page.c
    ${_ui}/menus/trade.c
    ${_ui}/menus/trainer_picture.c
    ${_ui}/menus/tvt.c
    ${_ui}/menus/vs.c
    ${_ui}/menus/wireless.c)

# the interface's engine (engine/ui/core/core.h)
set(EIDOS_CORE_UI_SOURCES
    ${_ui}/core/debug_battle.c
    ${_ui}/core/preview_scene.c
    ${_ui}/core/debug_game.c
    ${_ui}/core/frame.c
    ${_ui}/core/input.c
    ${_ui}/core/motion.c
    ${_ui}/core/notices.c
    ${_ui}/core/preview.c
    ${_ui}/core/script.c)

# the title screen, its menu and the opening (engine/ui/title/title.h)
set(EIDOS_TITLE_UI_SOURCES
    ${_ui}/title/backdrop.c
    ${_ui}/title/boot.c
    ${_ui}/title/logo.c
    ${_ui}/title/logo_edge.c
    ${_ui}/title/menu.c
    ${_ui}/title/menu_page.c
    ${_ui}/title/mods.c
    ${_ui}/title/prepare.c
    ${_ui}/title/saves.c
    ${_ui}/title/style.c
    ${_ui}/title/style_cards.c
    ${_ui}/title/light_page.c
    ${_ui}/title/title.c
    ${_ui}/title/update.c
    ${_ui}/title/version.c)

# the field (engine/ui/field/field.h)
set(EIDOS_FIELD_UI_SOURCES
    ${_ui}/field/cards.c
    ${_ui}/field/cgear.c
    ${_ui}/field/cgear_menu.c
    ${_ui}/field/cgear_page.c
    ${_ui}/field/dark.c
    ${_ui}/field/field.c
    ${_ui}/field/lower.c
    ${_ui}/field/lower_cards.c
    ${_ui}/field/menu.c
    ${_ui}/field/stick.c
    ${_ui}/field/weather.c)

# the battle (engine/ui/battle/battle.h)
set(EIDOS_BATTLE_UI_SOURCES
    ${_ui}/battle/action.c
    ${_ui}/battle/bag.c
    ${_ui}/battle/choice.c
    ${_ui}/battle/gauges.c
    ${_ui}/battle/levelup.c
    ${_ui}/battle/message.c
    ${_ui}/battle/modal.c
    ${_ui}/battle/move.c
    ${_ui}/battle/page.c
    ${_ui}/battle/party.c
    ${_ui}/battle/plain.c
    ${_ui}/battle/rotation.c
    ${_ui}/battle/scene.c
    ${_ui}/battle/shell.c
    ${_ui}/battle/target.c
    ${_ui}/battle/tiles.c)

# the party list, the summary pages and the evolution (engine/ui/party/party.h)
set(EIDOS_PARTY_UI_SOURCES
    ${_ui}/party/common.c
    ${_ui}/party/eviv.c
    ${_ui}/party/evolution.c
    ${_ui}/party/forget.c
    ${_ui}/party/list.c
    ${_ui}/party/pages.c
    ${_ui}/party/summary.c
    ${_ui}/party/summary_page.c)

# the settings screen's model (engine/platform/settings_ui/sui.h)
set(EIDOS_SETTINGS_UI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/change.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/input.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/keyboard.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/move.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/multiplayer.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/names.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/page.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/rows.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/session.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/session_rows.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/tabs.c
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/platform/settings_ui/text.c)

# speech and navigation for players who cannot see the screen (engine/access/access.h)
file(GLOB EIDOS_ACCESS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/engine/access/*.c)
# its test tools: the trace of the map, the walks to everything (docs/test-switches.md); -DEIDOS_ACCESS_TESTS=ON builds them in
option(EIDOS_ACCESS_TESTS "Build the test tools of the speech and navigation (engine/access/test)" OFF)
if(EIDOS_ACCESS_TESTS)
    file(GLOB EIDOS_ACCESS_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/engine/access/test/*.c)
    list(APPEND EIDOS_ACCESS_SOURCES ${EIDOS_ACCESS_TEST_SOURCES})
endif()
# heard.c goes with its wrap options (CMakeLists.txt)
list(FILTER EIDOS_ACCESS_SOURCES EXCLUDE REGEX "/heard\\.c$")
# The Vita has no voice, and speech keeps about 0.5 MB of memory: its hooks
# (engine/access/hooks.h) stay empty there.
if(VITA)
    set(EIDOS_ACCESS_SOURCES)
endif()
