# cmake/ui_sources.cmake -- the interface's screens that take several files.

set(_ui ${CMAKE_CURRENT_SOURCE_DIR}/engine/ui)

# the game's menus, one file a screen (engine/ui/menus/menus.h)
set(EIDOS_MENU_SOURCES
    ${_ui}/menus/card.c
    ${_ui}/menus/catch.c
    ${_ui}/menus/cgear_help.c
    ${_ui}/menus/common.c
    ${_ui}/menus/demo3d.c
    ${_ui}/menus/egg.c
    ${_ui}/menus/ending.c
    ${_ui}/menus/entree.c
    ${_ui}/menus/geonet.c
    ${_ui}/menus/link_trade.c
    ${_ui}/menus/oekaki.c
    ${_ui}/menus/online.c
    ${_ui}/menus/options.c
    ${_ui}/menus/relearn.c
    ${_ui}/menus/save.c
    ${_ui}/menus/spin_trade.c
    ${_ui}/menus/survey.c
    ${_ui}/menus/taglog.c
    ${_ui}/menus/townmap.c
    ${_ui}/menus/trade.c
    ${_ui}/menus/tvt.c
    ${_ui}/menus/vs.c
    ${_ui}/menus/wireless.c)

# the interface's engine (engine/ui/core/core.h)
set(EIDOS_CORE_UI_SOURCES
    ${_ui}/core/debug_battle.c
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
    ${_ui}/title/menu.c
    ${_ui}/title/mods.c
    ${_ui}/title/prepare.c
    ${_ui}/title/saves.c
    ${_ui}/title/style.c
    ${_ui}/title/title.c
    ${_ui}/title/version.c)

# the field (engine/ui/field/field.h)
set(EIDOS_FIELD_UI_SOURCES
    ${_ui}/field/cards.c
    ${_ui}/field/cgear.c
    ${_ui}/field/dark.c
    ${_ui}/field/field.c
    ${_ui}/field/lower.c
    ${_ui}/field/lower_cards.c
    ${_ui}/field/menu.c
    ${_ui}/field/stick.c)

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
    ${_ui}/battle/party.c
    ${_ui}/battle/plain.c
    ${_ui}/battle/rotation.c
    ${_ui}/battle/scene.c
    ${_ui}/battle/shell.c
    ${_ui}/battle/target.c
    ${_ui}/battle/tiles.c)
