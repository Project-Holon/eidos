#
# games/bw2/access.cmake -- the speech for players who cannot see the screen
# (engine/access, docs/accessibility.md) in Black 2 and White 2.
#
# Its pages are bound to this game like the interface's (ui/sets/access), but
# they belong to the program and not to the window's library: the hooks of
# engine/access/hooks.h are weak, and a weak name brings no file out of a
# library.  What this game says in its own way is in ui/sets/access/*.c.
#
# Included after the targets eidos_window and eidos_bw2.
#
get_target_property(_window_sources eidos_window SOURCES)
set(_access_sources ${_window_sources})
list(FILTER _access_sources INCLUDE REGEX "/engine/access/|/ui/sets/access/")
list(FILTER _window_sources EXCLUDE REGEX "/engine/access/|/ui/sets/access/")
set_property(TARGET eidos_window PROPERTY SOURCES ${_window_sources})

add_library(eidos_bw2_access OBJECT ${_access_sources})
add_dependencies(eidos_bw2_access eidos_bw2_ui)
target_include_directories(eidos_bw2_access PRIVATE ${_bw2_ui}/engine/access ${_e}/access
    $<TARGET_PROPERTY:eidos_window,INCLUDE_DIRECTORIES>)
target_link_libraries(eidos_bw2_access PRIVATE eidos_window)     # (its options and headers)
target_compile_definitions(eidos_bw2_access PRIVATE ACC_HOOKS_HERE=1
    $<TARGET_PROPERTY:eidos_window,COMPILE_DEFINITIONS>)
target_compile_options(eidos_bw2_access PRIVATE -O2)
target_sources(eidos_bw2 PRIVATE $<TARGET_OBJECTS:eidos_bw2_access>)
# its test tour (docs/test-switches.md), as in cmake/ui_sources.cmake
option(EIDOS_ACCESS_TESTS "Build the test tools of the speech and navigation (engine/access/test)" OFF)
if(EIDOS_ACCESS_TESTS)
    target_sources(eidos_bw2_access PRIVATE ${_e}/access/test/nav_tour.c ${_bw2}/access_tests.c)
endif()

# What the speech hears of the game (engine/access/heard.c), as in
# CMakeLists.txt, with this game's overlays.  The text streams' three wraps are
# text_instant.c's, in build.cmake.
target_link_options(eidos_bw2 PRIVATE
    "-Wl,--wrap=BMP_MENULIST_Main"
    "-Wl,--wrap=BMP_MENU_ProcessYesNo"
    "-Wl,--wrap=BMP_MENU_ProcessInput"
    "-Wl,--wrap=APP_TASKMENU_UpdateMenu"
    "-Wl,--wrap=ov036_FIELD_MSGBG_BgWinMain"
    "-Wl,--wrap=ov036_FIELD_MSGBG_SpWinPrintStr"
    "-Wl,--wrap=ov036_FIELD_MSGBG_MsgWinPrintMsg"
    "-Wl,--wrap=ov036_FIELD_MSGBG_MsgWinPrintStr"
    "-Wl,--wrap=APP_TASKMENU_WIN_Create"
    "-Wl,--wrap=APP_TASKMENU_WIN_CreateEx"
    "-Wl,--wrap=APP_TASKMENU_WIN_SetActive"
    "-Wl,--wrap=ov035_EL_SCOREBOARD_CreateLamp"
    "-Wl,--wrap=ov035_EL_SCOREBOARD_DeleteLamp"
    "-Wl,--wrap=BMP_OAM_Create"
    "-Wl,--wrap=BMP_OAM_Delete"
    "-Wl,--wrap=TOUCHPANEL_HitTrg"
    "-Wl,--wrap=BMP_WIN_Create"
    "-Wl,--wrap=PRINTSYS_PrintQue"
    "-Wl,--wrap=PRINTSYS_PrintQueColor"
    "-Wl,--wrap=PRINTSYS_Print"
    "-Wl,--wrap=PRINTSYS_PrintColor"
    "-Wl,--wrap=BMP_Clear"
    "-Wl,--wrap=BMP_FillRect"
    "-Wl,--wrap=BMP_Delete")
