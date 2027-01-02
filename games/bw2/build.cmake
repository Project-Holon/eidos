#
# games/bw2/build.cmake -- the build of Black 2 and White 2 (EIDOS_GAME=bw2).
#
# CMakeLists.txt includes this file and stops: the machine (sdk/), the
# renderer (engine/g2d, engine/g3d), the frame loop, the sound, the window and
# the interface (engine/ui, bound to this game by tools/uibind.py) are compiled
# with the game's own boot and overlays, and nothing else.  No mod layer:
# games/bw2/boot.c is the program.  docs/bw2.md says what the parts are.
#
#   ALETHEIA_ROOT       the game's source tree (src/game, layout/)
#   BW_DATA_ROOT        the player's extracted data of that game
#   EIDOS_BLACK_ROOT    Black's tree, whose names tools/portcopy.py reads to
#                       carry the port's sources over
#   EIDOS_OVERLAYS      the overlays to compile (ids, or ALL)
#
# One build for both games: it has English Black 2's layout, and White 2's
# images are laid out as Black 2's when they are read (sdk/langmap.c), as
# White's are in Black's build.  Both folders above are Black 2's.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "EIDOS_GAME=bw2 builds with 32-bit pointers only (cmake/ilp32-toolchain.cmake)")
endif()
if(MSVC)
    message(FATAL_ERROR "EIDOS_GAME=bw2 builds with GCC only")
endif()

set(_bw2 ${CMAKE_CURRENT_SOURCE_DIR}/games/bw2)
set(ALETHEIA_ROOT "" CACHE PATH "The game's source tree")
set(EIDOS_BLACK_ROOT "" CACHE PATH "Black's source tree, for the names (tools/portcopy.py)")
set(EIDOS_BLACK_EXTRACT "" CACHE PATH "Black's extracted programs (arm9_dec.bin, overlays_dec/), to compare functions")
set(BW_DATA_ROOT "" CACHE STRING "The player's extracted NitroFS tree")
# (the title alone needs 11;12;27;29;32;162;264;331)
set(EIDOS_OVERLAYS ALL CACHE STRING
    "Overlays compiled into the program: ids separated by ';', or ALL")
set(_bw2_addrs ${_bw2}/port_addrs.txt)
set(_bw2_own --own ${_bw2}/ov)
get_filename_component(ALETHEIA_ROOT "${ALETHEIA_ROOT}" ABSOLUTE)
foreach(_d ${ALETHEIA_ROOT}/src/game ${ALETHEIA_ROOT}/layout ${EIDOS_BLACK_ROOT}/src/game)
    if(NOT IS_DIRECTORY "${_d}")
        message(FATAL_ERROR "EIDOS_GAME=bw2: no folder ${_d}")
    endif()
endforeach()
# A release is built on a machine with no ROM (docs/release.md): the build
# then compares and reads nothing of it.  Any other build has the data.
if(NOT EIDOS_RELEASE AND NOT IS_DIRECTORY "${BW_DATA_ROOT}/a")
    message(FATAL_ERROR "EIDOS_GAME=bw2: no folder ${BW_DATA_ROOT}/a")
endif()
file(TO_CMAKE_PATH "${BW_DATA_ROOT}" BW_DATA_ROOT_ABS)
get_filename_component(_bw2_extract "${BW_DATA_ROOT_ABS}" DIRECTORY)

# Every generator runs with the game named, at configure and at build time
# (tools/games.py).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(Python3_EXECUTABLE ${CMAKE_COMMAND} -E env EIDOS_GAME=bw2 EIDOS_SOURCE_TREE=game
    EIDOS_BW2_DECLARED=${CMAKE_BINARY_DIR}/declared_set.txt
    PYTHONDONTWRITEBYTECODE=1 ${Python3_EXECUTABLE})
set(ENV{EIDOS_GAME} bw2)
set(ENV{EIDOS_BW2_DECLARED} ${CMAKE_BINARY_DIR}/declared_set.txt)
set(ENV{EIDOS_SOURCE_TREE} game)

# --- compiler settings: CMakeLists.txt's for the 32-bit Windows build --------

add_compile_options(-Wall -Wextra -fsigned-char -ftrivial-auto-var-init=zero)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    include(${_bw2}/wasm.cmake)     # the module of the 64-bit programs
elseif(VITA)
    include(${_bw2}/vita.cmake)     # the PS Vita's second program
else()
    add_compile_options(-mno-align-double)
endif()
if(WIN32)
    add_compile_options(-mno-ms-bitfields -fno-unwind-tables -fno-asynchronous-unwind-tables)
endif()
set(EIDOS_HEAP_MATCHED ON)
# this game's numbers of species, items and pictures (sdk/game_numbers.h)
add_compile_definitions(EIDOS_GAME_NUMBERS_H="${_bw2}/game_numbers.h" EIDOS_SCRIPT_WIDTHS_H="${_bw2}/script_widths.h")
# this game's C takes 31 as "no type" and reads the type chart by the type
# count, so a mod can add types (sdk/type_chart.c)
add_compile_definitions(EIDOS_BW2=1 BW_GAME_TYPE_LIMIT=1)

# --- the functions the mods' events hang on, in this game --------------------

message(STATUS "EIDOS_GAME=bw2: the events' functions (tools/declport.py)")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/declport.py
    ${CMAKE_CURRENT_SOURCE_DIR}/mod/declared_set.txt ${CMAKE_CURRENT_SOURCE_DIR}/mod/hook_names.tsv
    ${_bw2}/declared_without.tsv)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/declport.py
        --black-root ${EIDOS_BLACK_ROOT} --root ${ALETHEIA_ROOT} --tables ${_bw2}/ui
        --without ${_bw2}/declared_without.tsv --out ${CMAKE_BINARY_DIR}/declared_set.txt
    RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/declport.py failed (${_rc})")
endif()

# --- the port's sources, with this game's names and addresses ----------------

set(_bw2_port ${CMAKE_BINARY_DIR}/port)
message(STATUS "EIDOS_GAME=bw2: the port's sources (tools/portcopy.py)")
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/portcopy.py
            --black-root ${EIDOS_BLACK_ROOT} --root ${ALETHEIA_ROOT}
            --files ${_bw2}/port_sources.txt --table ${_bw2_addrs}
            --exclusions ${CMAKE_CURRENT_SOURCE_DIR}/tools/armdata_exclusions.txt
                         ${CMAKE_BINARY_DIR}/armdata_exclusions.txt
            --out-dir ${_bw2_port}
    RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/portcopy.py failed (${_rc}); see ${_bw2_port}/portcopy_report.txt")
endif()
file(STRINGS ${_bw2}/port_sources.txt _bw2_files REGEX "^[^#]*[.]c$")
set(BW_SDK_SOURCES)
foreach(_f ${_bw2_files})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${_f})
    if(NOT _f MATCHES "^sdk/asm/")      # (taken by the boot's plan, --asm-dir)
        list(APPEND BW_SDK_SOURCES ${_bw2_port}/${_f})
    endif()
endforeach()
list(APPEND BW_SDK_SOURCES ${_bw2}/port.c ${_bw2}/items.c ${_bw2}/world/film_clap.c)

# --- the other languages' cartridges: sdk/langmap.c, with this game's maps ---

set(EIDOS_BW2_MAPS "${ALETHEIA_ROOT}" CACHE PATH "the tree with the address maps, layout/langmap")
list(APPEND BW_SDK_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/sdk/langmap.c)
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/langmap_c.py
            ${EIDOS_BW2_MAPS} ${CMAKE_BINARY_DIR}/langmap/langmap_table.h black2
    RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/langmap_c.py failed (${_rc}): has EIDOS_BW2_MAPS the layout/langmap/ of the eight cartridges?")
endif()
file(GLOB _maps ${EIDOS_BW2_MAPS}/layout/langmap/*.tsv)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/langmap_c.py ${_maps})
set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/sdk/langmap.c APPEND PROPERTY INCLUDE_DIRECTORIES
    ${CMAKE_BINARY_DIR}/langmap)
set(_lang BW_LANG_BASE_CODE="IREO" BW_LANG_BASE_NAME="English Black 2")
set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/sdk/langmap.c ${_bw2_port}/sdk/overlay_image.c APPEND PROPERTY
    COMPILE_DEFINITIONS ${_lang} "BW_LANG_SECOND='D'" BW_LANG_HAS_BYTE_WORDS=1)
# (the release number, for a mod's `eidos` line)
set_property(SOURCE ${_bw2_port}/sdk/vfs.c APPEND PROPERTY
    COMPILE_DEFINITIONS "EIDOS_RELEASE_VERSION=\"${PROJECT_VERSION}\"")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/portcopy.py ${_bw2}/port_sources.txt
    ${_bw2_addrs} ${_bw2}/tables.py)
# (tables.py changed: the configure writes armdata_exclusions.txt again, which
# is what tools/armdata.py's rule waits for)

set(_e ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set(_bw2_engine
    ${_e}/g2d/bg.c ${_e}/g2d/bg_affine.c ${_e}/g2d/window.c ${_e}/g2d/hwcompose.c
    ${_e}/g2d/compose.c ${_e}/g2d/affine.c ${_e}/g2d/par.c ${_e}/g2d/lzss.c
    ${_e}/g2d/resources.c ${_e}/g2d/rig.c ${_e}/g2d/sheet_pages.c
    ${_e}/g3d/mtx.c ${_e}/g3d/texture.c ${_e}/g3d/nsbmd.c ${_e}/g3d/gx.c
    ${_e}/g3d/raster.c ${_e}/g3d/light.c ${_e}/g3d/hw3d.c ${_e}/g3d/picture.c
    ${_e}/frame/frame.c ${_e}/frame/prof.c)
set(_bw2_audio
    ${_e}/audio/sdat.c ${_e}/audio/sbnk.c ${_e}/audio/swav.c ${_e}/audio/sseq.c
    ${_e}/audio/mixer.c ${_e}/audio/player.c)

set(BW_OVERLAY_TABLE ${CMAKE_BINARY_DIR}/overlay_table.c)
add_library(eidos STATIC ${BW_SDK_SOURCES} ${_bw2_engine} ${_bw2_audio} ${BW_OVERLAY_TABLE})
target_include_directories(eidos PUBLIC
    ${_bw2_port}/sdk ${_e}/g2d ${_e}/g3d ${_e}/frame ${_e}/audio)
target_compile_definitions(eidos PUBLIC
    EIDOS_HEAP_MATCHED=1 EIDOS_TCBL_MATCHED=1 EIDOS_NATIVE_CARD_STATE=1)
target_compile_definitions(eidos PRIVATE BW_ARM7_SND_DRIVER=1 EIDOS_GAME_SAVE_H="${_bw2}/save_layout.h")
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")   # (its threads are the host's: sdk/wasm_host.h)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    target_link_libraries(eidos PUBLIC Threads::Threads)
endif()
# (the renderer and the sound at -O2 in every build type; the sound's sums
# in SSE, as tests/test_audio.c needs them)
set_property(SOURCE ${_bw2_engine} APPEND PROPERTY COMPILE_OPTIONS -O2)
set_property(SOURCE ${_bw2_audio} APPEND PROPERTY COMPILE_OPTIONS -O2)
set_property(SOURCE ${_bw2_port}/sdk/mem_fast.c APPEND PROPERTY COMPILE_OPTIONS -O2 -fno-builtin)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
    if(NOT VITA)
        set_property(SOURCE ${_bw2_audio} APPEND PROPERTY COMPILE_OPTIONS -msse2 -mfpmath=sse)
    endif()
    set_property(SOURCE ${_bw2_port}/sdk/mem_fast.c APPEND PROPERTY COMPILE_OPTIONS -fno-tree-loop-distribute-patterns)
endif()
# (the files that hand structs to Win32 and the C library)
file(GLOB _bw2_native ${_bw2_port}/sdk/plat_*.c)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI" AND NOT VITA)   # (there: bw2_wasm_layout, at the end)
    set_property(SOURCE ${_bw2_native} APPEND PROPERTY COMPILE_OPTIONS -malign-double)
endif()
set(_bw2_native_layout ${_bw2_native})

# (the relay: sdk/mod_net.c, with TLS where Mbed TLS is)
set(EIDOS_NET_SOURCE ${_bw2_port}/sdk/mod_net.c)
set(_bw2_python ${Python3_EXECUTABLE})      # (Mbed TLS looks for the program alone, without this file's settings)
list(GET Python3_EXECUTABLE -1 Python3_EXECUTABLE)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/mbedtls.cmake)
set(Python3_EXECUTABLE ${_bw2_python})
if(WIN32)
    target_link_libraries(eidos PUBLIC ws2_32)
endif()

set(BW_BUILD_SOURCE_LIST ${CMAKE_BINARY_DIR}/eidos_sources.txt)
file(GENERATE OUTPUT ${BW_BUILD_SOURCE_LIST}
     CONTENT "$<JOIN:$<TARGET_PROPERTY:eidos,SOURCES>,\n>\n")
add_custom_command(
    OUTPUT ${BW_OVERLAY_TABLE}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/overlay_table.py
            --aletheia-root ${ALETHEIA_ROOT} --sources ${BW_BUILD_SOURCE_LIST}
            --out ${BW_OVERLAY_TABLE}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/overlay_table.py ${_bw2}/tables.py
            ${ALETHEIA_ROOT}/layout/layout.json ${ALETHEIA_ROOT}/layout/symbols_sdk.txt
            ${BW_BUILD_SOURCE_LIST}
    COMMENT "Generating the overlay table"
    VERBATIM)

# --- the shared generators ---------------------------------------------------

set(EIDOS_ALETHEIA_PIN_CHECKED TRUE)    # (docs/aletheia-pin.md is Black's tree)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/dsaddr.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/armdata.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/overlays.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ui_sources.cmake)
set(EIDOS_ARMDATA_EXCLUSIONS ${CMAKE_BINARY_DIR}/armdata_exclusions.txt)
# Black's overlay patches, exclusions and asm bodies are not this game's: it
# has its own in games/bw2/ov and games/bw2/ovlink_exclusions.txt.
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/none)
file(WRITE ${CMAKE_BINARY_DIR}/none.txt "# none\n")
# (Black's patches of functions that are the same here come along:
# tools/patchport.py, games/bw2/ov/black.tsv)
set(_bw2_ov ${CMAKE_BINARY_DIR}/ov)
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/patchport.py
            --black-root ${EIDOS_BLACK_ROOT} "--black-extract=${EIDOS_BLACK_EXTRACT}"
            --root ${ALETHEIA_ROOT} "--extract=${_bw2_extract}"
            --names ${_bw2}/ui/names.tsv --list ${_bw2}/ov/black.tsv
            ${_bw2_own} --out-dir ${_bw2_ov}
    RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/patchport.py failed (${_rc})")
endif()
file(GLOB _bw2_ov_files ${_bw2}/ov/*)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/patchport.py ${_bw2_ov_files})
list(APPEND EIDOS_OVLINK_PLATFORM_ARGS
    --port-ov-dir ${_bw2_ov} --asm-dir ${CMAKE_BINARY_DIR}/none
    --ov-exclusions ${_bw2}/ovlink_exclusions.txt
    --exclusions ${EIDOS_ARMDATA_EXCLUSIONS})
# A function that ends without a value gives the DS caller what r0 holds and
# the host's garbage: the build says which.
# (GCC's build does; for Clang the option also covers what it calls an error.)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
    list(REMOVE_ITEM EIDOS_OVL_MATCHED_OPTIONS -Wno-return-type)
endif()
set(EIDOS_OVL_ARM9_IMAGE ${_bw2_extract}/arm9_dec.bin)

# The interface: the pages of ui/pages.txt with this game's names, offsets,
# overlays and archives in the place of Black's (tools/uibind.py, which stops
# the configure at anything it cannot place).
set(_bw2_ui ${CMAKE_BINARY_DIR}/ui)
message(STATUS "EIDOS_GAME=bw2: the interface's sources (tools/uibind.py)")
set(_bw2_uibind ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/uibind.py
    --black-root ${EIDOS_BLACK_ROOT} --root ${ALETHEIA_ROOT} --tables ${_bw2}/ui
    --out-dir ${_bw2_ui} --cc ${CMAKE_C_COMPILER})
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    list(APPEND _bw2_uibind --wasm)
elseif(VITA)
    list(APPEND _bw2_uibind --vita)
endif()
execute_process(COMMAND ${_bw2_uibind} RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/uibind.py failed (${_rc})")
endif()
file(GLOB _bw2_page_lists CONFIGURE_DEPENDS ${_bw2}/ui/pages.txt ${_bw2}/ui/sets/*/pages.txt)
set(_bw2_pages)
foreach(_f ${_bw2_page_lists})
    file(STRINGS ${_f} _t REGEX "^[^#]*[.]c$")
    list(APPEND _bw2_pages ${_t})
endforeach()
list(REMOVE_DUPLICATES _bw2_pages)
set(_bw2_ui_sources)
foreach(_f ${_bw2_pages})
    list(APPEND _bw2_ui_sources ${_bw2_ui}/${_f})
    if(_f MATCHES "^sdk/mod_rule/")     # (engine/world/sunk has a rule.h too)
        set_source_files_properties(${_bw2_ui}/${_f} PROPERTIES
            INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_rule)
    elseif(_f MATCHES "^(engine/world/remade)/(.*/)?[^/]*[.]c$")     # (its own folder's header)
        set_source_files_properties(${_bw2_ui}/${_f} PROPERTIES INCLUDE_DIRECTORIES
            "${CMAKE_CURRENT_SOURCE_DIR}/${CMAKE_MATCH_1}/${CMAKE_MATCH_2};${CMAKE_CURRENT_SOURCE_DIR}/${CMAKE_MATCH_1}")
    endif()
endforeach()
# The stamp of what makes the remade models (cmake/remade_stamp.cmake), with this game's rows.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/world_sources.cmake)
set(_bw2_stamp ${CMAKE_BINARY_DIR}/remade_stamp/remade_stamp.h)
set(_bw2_stamp_in ${EIDOS_REMADE_MODEL_SOURCES} ${_bw2}/world/remade.c ${_bw2}/world/remade_own.inc ${_bw2}/world/remade_names.inc)
add_custom_command(
    OUTPUT ${_bw2_stamp}
    COMMAND ${CMAKE_COMMAND} "-DFILES=${_bw2_stamp_in}" -DOUT=${_bw2_stamp} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/remade_stamp.cmake
    DEPENDS ${_bw2_stamp_in} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/remade_stamp.cmake
    COMMENT "The remade models' stamp" VERBATIM)
set_source_files_properties(${_bw2_ui}/engine/world/map/store.c PROPERTIES
    OBJECT_DEPENDS ${_bw2_stamp} INCLUDE_DIRECTORIES ${CMAKE_BINARY_DIR}/remade_stamp)
# (the release number, for a mod's code)
set_property(SOURCE ${_bw2_ui}/sdk/mod_loader.c APPEND PROPERTY
    COMPILE_DEFINITIONS "BW_MOD_PORT_VERSION=\"${PROJECT_VERSION}\"")
# A changed page or table is bound again by the build; the configure runs again
# only for another list of pages or tables.
file(STRINGS ${_bw2_ui}/files.txt _bw2_bound)
set(_bw2_bound_in ${_bw2_bound})
list(FILTER _bw2_bound_in EXCLUDE REGEX "[.]inc$")
list(TRANSFORM _bw2_bound_in PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
list(TRANSFORM _bw2_bound PREPEND ${_bw2_ui}/)
file(GLOB _bw2_ui_tables CONFIGURE_DEPENDS ${_bw2}/ui/*.tsv ${_bw2}/ui/own/*.inc
    ${_bw2}/ui/sets/*/*.tsv ${_bw2}/ui/sets/*/own/*.inc)
add_custom_command(
    OUTPUT ${_bw2_ui}/bound.stamp
    BYPRODUCTS ${_bw2_bound}
    COMMAND ${_bw2_uibind}
    COMMAND ${CMAKE_COMMAND} -E touch ${_bw2_ui}/bound.stamp
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/uibind.py ${CMAKE_CURRENT_SOURCE_DIR}/tools/game_offsets.tsv
            ${_bw2_bound_in} ${_bw2_page_lists} ${_bw2_ui_tables}
    COMMENT "Binding the interface's pages (tools/uibind.py)"
    VERBATIM)
add_custom_target(eidos_bw2_ui DEPENDS ${_bw2_ui}/bound.stamp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_bw2_page_lists})
set(_bw2_settings
    ${_e}/platform/settings.c ${EIDOS_SETTINGS_UI_SOURCES} ${_e}/platform/port_keyboard.c
    ${_e}/platform/plat_replace.c ${_e}/platform/text_instant.c
    ${CMAKE_CURRENT_SOURCE_DIR}/install/fsutil.c ${CMAKE_CURRENT_SOURCE_DIR}/install/picker.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_popup.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_tracker.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/battle_sprites.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/ui_box.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/battle_yesno.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_hooks.c    # battle_yesno.c asks mod_hooks.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/battle_fixed.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/ui_demo3d.c      # a scene over both screens, for ov/patch_ov293_demo3d_engine.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/port_reset.c
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs/reimpl_vm_control.c      # the script machines, with a mod's commands
    # what a mod's code reaches that reads nothing of the game
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_world.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_wasm.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/md5.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_hook_names.c
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_web.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/net_https.c)

file(GLOB _bw2_set_sources CONFIGURE_DEPENDS ${_bw2}/ui/sets/*/*.c)
# the game's own interface styles
file(GLOB _bw2_themes CONFIGURE_DEPENDS ${_bw2}/themes/*.c ${_bw2}/themes/*/*.c)
set(_bw2_window
    ${_bw2_set_sources} ${_bw2_themes}
    ${_bw2}/online.c ${_e}/boot/hold.c ${_e}/boot/scripted_net.c
    ${_bw2}/window.c ${_bw2}/window_off.c ${_bw2}/nomods.c ${_bw2}/mods.c ${_bw2}/norate.c ${_bw2}/settings_proc.c
    ${_bw2}/world/sweep.c ${_bw2}/world/remade.c ${_bw2}/world/flight_wide.c ${_bw2}/world/film_wide.c
    ${_bw2}/world/battle_views.c
    ${_bw2_ui_sources} ${_bw2}/ui/recipes.c ${_bw2}/ui/cgear.c ${_bw2}/ui/tournament.c ${_bw2}/ui/unbound.c
    # the player's look: Nate or Rosa in their own colours
    ${_e}/avatar/avatar.c ${_e}/avatar/avatar_color.c ${_e}/avatar/avatar_field.c
    ${_bw2}/avatar/sets.c ${_bw2}/avatar/masks.c ${CMAKE_CURRENT_SOURCE_DIR}/stubs/reimpl_fldmmdl_objcode.c
    ${_bw2}/ui/text_places.c ${_e}/ui/keyboard_parts.c ${_bw2_settings}
    ${_e}/boot/render.c ${_e}/boot/beside.c ${_e}/boot/capture.c ${_e}/boot/refresh.c ${_e}/boot/speed.c
    ${_e}/boot/sound_categories.c
    ${_e}/platform/platform.c ${_e}/platform/plat_embed.c ${_e}/platform/geometry.c
    ${_e}/platform/font.c ${_e}/platform/mod_panel_draw.c ${_e}/platform/plat_fps.c ${_e}/platform/plat_gl.c ${_e}/platform/plat_g3d.c
    ${_e}/platform/plat_sun.c ${_e}/platform/plat_gl3d.c ${_e}/platform/plat_gl2d.c
    ${_e}/platform/plat_gl_view.c ${_e}/platform/plat_gl_ops.c
    # the player's start: the ROM read, the window that asks for it, the folders
    ${_bw2}/start.c ${_bw2}/title_menu.c ${CMAKE_CURRENT_SOURCE_DIR}/install/family.c ${_e}/boot/user_dir.c
    ${_e}/boot/profile.c ${_e}/boot/pairs.c ${_e}/boot/launcher.c ${_e}/boot/serve.c ${_e}/boot/test_saves.c $<$<NOT:$<PLATFORM_ID:WASI>>:${CMAKE_CURRENT_SOURCE_DIR}/host/preview.c> ${_e}/boot/check_mod.c ${_e}/platform/wizard.c
    ${CMAKE_CURRENT_SOURCE_DIR}/install/sha1.c ${CMAKE_CURRENT_SOURCE_DIR}/install/blz.c
    ${CMAKE_CURRENT_SOURCE_DIR}/install/ndsrom.c ${CMAKE_CURRENT_SOURCE_DIR}/install/setup.c
    ${CMAKE_CURRENT_SOURCE_DIR}/install/profiles.c ${CMAKE_CURRENT_SOURCE_DIR}/install/location.c)

# Light and shade on the battle's sprites, and the threads that make its sheets.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shade_sources.cmake)
list(APPEND _bw2_window ${EIDOS_SHADE_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/sdk/plat_crew.c ${CMAKE_CURRENT_SOURCE_DIR}/sdk/sun_data.c)
if(CMAKE_C_FLAGS MATCHES "EIDOS_PS4")   # (tools/build_ps4.py: a console with no OpenGL)
    list(APPEND _bw2_window ${_e}/platform/plat_sdlgpu.c ${_e}/platform/plat_sdlgpu2d.c ${_e}/platform/plat_sdlgpu3d.c)
endif()
if(VITA)        # (no voice there, cmake/ui_sources.cmake: the speech's hooks stay empty)
    list(FILTER _bw2_window EXCLUDE REGEX "/engine/access/|/ui/sets/access/")
    list(APPEND _bw2_window ${_e}/boot/vita.c)
endif()

# --- the ARM9's program ------------------------------------------------------

set(_boot ${CMAKE_BINARY_DIR}/boot)
set(_gen ${_boot}/gen)
file(MAKE_DIRECTORY ${_boot})
# The port's C whose data names are the game's, and two functions this tree
# has no body for (the plan takes sdk/asm/ only in the place of an asm body).
set(_bw2_boot_port ${_bw2}/asm.c ${_bw2}/cartridge_check.c ${_bw2_port}/sdk/asm/func_02081E7C.c ${_bw2_port}/sdk/asm/func_020834B8.c)

file(GLOB _seeds RELATIVE ${ALETHEIA_ROOT}
     ${ALETHEIA_ROOT}/src/game/arm9/*.c ${ALETHEIA_ROOT}/src/game/arm9_autoload0_ITCM/*.c)
string(REPLACE ";" "\n" _t "${_seeds}")
file(WRITE ${_boot}/boot_seeds.txt "${_t}\n")
# crt0.c is the DS's start-up; the port starts the game itself.
file(WRITE ${_boot}/shim_replaced.txt "src/game/arm9/crt0.c\n")
# (the window's sources too: sdk/field_time.c has functions of the game's own)
string(REPLACE ";" "\n" _t "${BW_SDK_SOURCES};${_bw2_window}")
file(WRITE ${_boot}/shim_sources.txt "${_t}\n")
file(WRITE ${_boot}/shim_sources_gen.txt
    "${_t}\n${CMAKE_BINARY_DIR}/ovl/boot/ovl_dispatch.c\n${CMAKE_BINARY_DIR}/ovl/boot/ovl_arm9_stubs.c\n")
string(REPLACE ";" "\n" _t "${_bw2_boot_port}")
file(WRITE ${_boot}/port_sources.txt "${_t}\n")
file(WRITE ${_boot}/library_matched.txt "\n")

message(STATUS "EIDOS_GAME=bw2: planning the boot (tools/bootlink.py plan)")
execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/bootlink.py plan
            --aletheia-root ${ALETHEIA_ROOT} --seed-file ${_boot}/boot_seeds.txt
            --exclude-file ${_boot}/shim_replaced.txt
            --shim-sources ${_boot}/shim_sources.txt
            --shim-sources ${_boot}/port_sources.txt
            --port-sources ${_boot}/port_sources.txt
            --define EIDOS_HEAP_MATCHED=1
            --library-matched ${_boot}/library_matched.txt
            --asm-dir ${_bw2_port}/sdk/asm
            --arm9-image ${EIDOS_OVL_ARM9_IMAGE}
            --out-dir ${_boot}
    RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(REPLACE "\n" "\n   " _out "${_out}")
message(STATUS "boot:\n   ${_out}")
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/bootlink.py plan failed (${_rc}):\n${_err}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/bootlink.py ${CMAKE_CURRENT_SOURCE_DIR}/tools/closure.py)
file(STRINGS ${_boot}/boot_matched.txt _game)
file(STRINGS ${_boot}/boot_asm_subst.txt _asm)
set(EIDOS_GAME_CUT_LIST ${_boot}/boot_cuts.txt)

eidos_dsaddr(_copies ${_game})
string(REPLACE ";" "\n" _t "${_game}")
file(GENERATE OUTPUT ${_boot}/armdata_sources.txt
     CONTENT "$<JOIN:$<TARGET_PROPERTY:eidos,SOURCES>,\n>\n$<JOIN:${_bw2_window},\n>\n${_t}\n")
eidos_armdata(bw_arm9_data CODE_SCAN
    SOURCES_LIST ${_boot}/armdata_sources.txt
    BIND ${_bw2_boot_port} ${_asm})

# One wrapper per unit: its link header, then the unit (cmake/boot.cmake).
set(_wrappers)
set(_game_wrappers)
set(_headers)
foreach(_src ${_game} ${_bw2_boot_port} ${_asm})
    file(RELATIVE_PATH _rel "${ALETHEIA_ROOT}" "${_src}")
    if(_rel MATCHES "^\\.\\./" OR IS_ABSOLUTE "${_rel}")
        get_filename_component(_rel "${_src}" NAME)
        set(_rel "port/${_rel}")
        set(_inner ${_src})
        set(_is_game OFF)
    else()
        eidos_dsaddr_path(_inner ${_src})
        set(_is_game ON)
    endif()
    string(REGEX REPLACE "\\.c$" "" _n "${_rel}")
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" _n "${_n}")
    set(_hdr ${_gen}/include/${_n}.h)
    set(_wrap ${_boot}/unit/${_n}.c)
    file(GENERATE OUTPUT ${_wrap} CONTENT "#include \"${_hdr}\"\n#include \"${_inner}\"\n")
    get_filename_component(_dir "${_src}" DIRECTORY)
    set_source_files_properties(${_wrap} PROPERTIES INCLUDE_DIRECTORIES "${_dir}")
    set_property(SOURCE ${_wrap} APPEND PROPERTY OBJECT_DEPENDS ${_hdr} ${_inner})
    list(APPEND _headers ${_hdr})
    list(APPEND _wrappers ${_wrap})
    if(_is_game)
        list(APPEND _game_wrappers ${_wrap})
    else()
        list(APPEND _port_wrappers ${_wrap})
    endif()
endforeach()
add_custom_target(eidos_boot_copies DEPENDS ${_copies})
add_custom_command(
    OUTPUT ${_headers} ${_gen}/boot_link.c ${_gen}/boot_link_report.txt
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/bootlink.py generate
            --aletheia-root ${ALETHEIA_ROOT} --plan-dir ${_boot}
            --shim-sources ${_boot}/shim_sources_gen.txt
            --port-sources ${_boot}/port_sources.txt
            --armdata-header ${bw_arm9_data_H}
            --arm9-image ${EIDOS_OVL_ARM9_IMAGE}
            --define EIDOS_HEAP_MATCHED=1 --out-dir ${_gen}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/bootlink.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/closure.py
            ${_boot}/boot_matched.txt ${bw_arm9_data_H} ${BW_SDK_SOURCES} ${_bw2_boot_port}
            ${CMAKE_BINARY_DIR}/ovl/boot/ovl_dispatch.c
            ${CMAKE_BINARY_DIR}/ovl/boot/ovl_arm9_stubs.c
    COMMENT "Generating the boot's link headers, constants and stubs"
    VERBATIM)

add_library(eidos_boot_game OBJECT ${_wrappers} ${_gen}/boot_link.c ${bw_arm9_data_C})
add_dependencies(eidos_boot_game eidos_boot_copies)
target_include_directories(eidos_boot_game PRIVATE
    $<TARGET_PROPERTY:eidos,INTERFACE_INCLUDE_DIRECTORIES>
    ${ALETHEIA_ROOT}/src/game/arm9)
target_compile_definitions(eidos_boot_game PRIVATE
    $<TARGET_PROPERTY:eidos,INTERFACE_COMPILE_DEFINITIONS>)
# The game's warnings are its own (cmake/overlays.cmake), and its C library
# keeps its own names beside the host's (CMakeLists.txt, "The game's own C
# library").
set(_msl)
foreach(_f atof atoi atoll copysign cos fabs fclose floor fread frexp fseek ftell fwide
        ldexp memchr memmove nan pow qsort rand rewind scalbn sin sprintf srand strcat
        strchr strcmp strcpy strcspn strlen strncmp strncpy strstr strtod strtol strtoll
        strtoul vsnprintf wcscpy wcslen)
    list(APPEND _msl ${_f}=MSL_${_f})
endforeach()
set_property(SOURCE ${_game_wrappers} APPEND PROPERTY COMPILE_OPTIONS
    ${EIDOS_OVL_MATCHED_OPTIONS} -Wno-missing-field-initializers -Wno-sizeof-array-div
    -Wno-shift-negative-value -Wno-misleading-indentation)
set_property(SOURCE ${_game_wrappers} APPEND PROPERTY COMPILE_DEFINITIONS ${_msl})

# --- the program -------------------------------------------------------------

# The window: the platform layer, the picture path and the settings of Black's
# program; what is not here answers in window_off.c and nomods.c.  Their
# headers name parts this build has not, so the shared sdk/ folder comes
# last, after this game's copies.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sdl3.cmake)
if(NOT EIDOS_SDL_FOUND)
    message(FATAL_ERROR "EIDOS_GAME=bw2 needs SDL3 (tools/fetch_sdl.py)")
endif()
set_property(SOURCE ${_bw2_ui}/sdk/mp.c APPEND PROPERTY COMPILE_DEFINITIONS "EIDOS_VERSION=\"${EIDOS_VERSION_STRING}\"")
add_library(eidos_window STATIC ${_bw2_window})
add_dependencies(eidos_window eidos_bw2_ui)
target_include_directories(eidos_window PRIVATE
    ${_bw2_ui}/sdk ${_bw2_ui}/engine/ui ${_bw2} $<TARGET_PROPERTY:eidos,INTERFACE_INCLUDE_DIRECTORIES>
    ${_e}/boot ${_e}/platform ${_e}/ui ${_e}/world ${_e}/world/map ${_e}/world/map/repair ${_e}/world/place ${_e}/world/sunk ${_e}/world/shade ${_e}/avatar ${CMAKE_CURRENT_SOURCE_DIR}/install
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
target_compile_definitions(eidos_window PRIVATE EIDOS_DEFAULT_DATA_ROOT="" EIDOS_WRAP_PMVOICE=1
    EIDOS_GAME_STYLES_H="${_bw2}/themes/styles.h"
    AREA_RECORDS=409)                   # the area records of a/0/1/3 (engine/world/map/map.h)
target_compile_options(eidos_window PRIVATE -O2)
# (as in CMakeLists.txt: the files that hand structs to SDL and Win32)
file(GLOB _bw2_native ${_e}/platform/*.c ${_e}/platform/settings_ui/*.c ${CMAKE_CURRENT_SOURCE_DIR}/install/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/sdk/plat_crew.c)
list(APPEND _bw2_native_layout ${_bw2_native} ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mod_wasm.c)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI" AND NOT VITA)
    set_property(SOURCE ${_bw2_native} APPEND PROPERTY COMPILE_OPTIONS -malign-double)
endif()
set(EIDOS_WASM_LIB eidos_window)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/wasm_runtime.cmake)
target_link_libraries(eidos_window PUBLIC eidos eidos_sdl3)
if(WIN32)
    target_link_libraries(eidos_window PUBLIC opengl32 shell32 ole32 comdlg32)
endif()

add_executable(eidos_bw2 ${CMAKE_CURRENT_SOURCE_DIR}/sdk/game_options.c ${_bw2}/boot.c ${_bw2}/live.c ${_bw2}/live_field.c ${_bw2}/debug.c ${_bw2}/readlog.c ${_bw2}/heap_room.c ${_bw2}/difficulty.c $<TARGET_OBJECTS:eidos_boot_game>)
target_link_libraries(eidos_bw2 PRIVATE eidos_window eidos)
if(NOT VITA)
    include(${_bw2}/access.cmake)    # the speech
endif()
if(WIN32)       # (as in CMakeLists.txt: the icon, and UTF-8 names for the files)
    enable_language(RC)
    target_sources(eidos_bw2 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/assets/eidos.rc)
endif()
target_include_directories(eidos_bw2 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/install)   # setup.h, by start.h
# (as in CMakeLists.txt: the interface's sounds play on the game's own thread,
# and the game's text streams go through the instant text setting)
# The game's interface styles and the setter of a roamer's record are asked
# for by weak names, which bring no file out of a library.
if(WIN32)       # (a C name has an underscore before it in a 32-bit Windows object)
    set(_u _)
else()
    set(_u)
endif()
target_link_options(eidos_bw2 PRIVATE
    "-Wl,-u,${_u}eidos_ui_game_themes"
    "-Wl,-u,${_u}bw2_roamer_set"
    "-Wl,--wrap=BTL_SETUP_AdjustPkmLvForChallengeKeys"  # the stats in Easy and Challenge Mode (difficulty.c)
    "-Wl,--wrap=GFL_HEAP_Init"                      # room for the third column of map blocks (heap_room.c)
    "-Wl,--wrap=GFL_HEAP_AllocMemory"               # which heap was too small (heap_room.c)
    "-Wl,--wrap=GFL_HEAP_CreateChildHeap"
    "-Wl,-u,${_u}bw_mod_hook_place"                 # asked for by a weak name (sdk/mod_wasm.c)
    "-Wl,--wrap=G3D_SYSTEM_DrawObject"              # the battle on the real map (sdk/battle_view.c)
    "-Wl,--wrap=G3D_SYSTEM_TransVramTextureAndCut"
    "-Wl,--wrap=G3D_SYSTEM_DrawObjectCulling"
    "-Wl,--wrap=G3D_CAMERA_Reset"
    "-Wl,--wrap=MCSS_Draw"
    "-Wl,--wrap=WAZA_TOOL_GetDamageType"            # a Z-Move's class
    "-Wl,--wrap=WAZA_TOOL_GetFlag"                  # a move's flag as a mod's rule gives it (sdk/move_flag_wrap.c)
    "-Wl,--wrap=MCSS_Add"                           # the sprites that are shaded (sdk/battle_shade.c)
    "-Wl,--wrap=MCSS_ReloadResource"
    "-Wl,--wrap=ov168_BTLV_MCSS_GetSlotPosition"
    "-Wl,--wrap=PM_VOICE_StopFinished"
    "-Wl,--wrap=NNSi_SndHandleSetSeqNo"
    "-Wl,--wrap=NNSi_SndHandleSetSeqArc"
    "-Wl,--wrap=PRINTSYS_PrintStream"
    "-Wl,--wrap=PRINTSYS_PrintStreamCallBack"
    "-Wl,--wrap=PRINTSYS_PrintStreamSetSpeed")
if(EIDOS_SDL_RUNTIME)
    add_custom_command(TARGET eidos_bw2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${EIDOS_SDL_RUNTIME}" "$<TARGET_FILE_DIR:eidos_bw2>"
        COMMENT "Copying SDL3.dll next to eidos_bw2")
endif()
# (as in CMakeLists.txt: the module of a program that has both)
option(EIDOS_ALL_GAMES "the module goes into a program with the other pair's module beside it" OFF)
if(EIDOS_ALL_GAMES)
    set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/install/family.c ${_e}/boot/pairs.c APPEND PROPERTY
        COMPILE_DEFINITIONS EIDOS_ALL_GAMES=1)
endif()
# No data folder is built in: a player's start asks for the ROM (start.c), a
# test names one (--data-root, BW_DATA_ROOT).
if(WIN32 AND EIDOS_RELEASE)
    target_link_options(eidos_bw2 PRIVATE -mwindows)    # (as in CMakeLists.txt: no console beside the game)
endif()
eidos_overlays(boot
    TARGET eidos_bw2
    OVERLAYS ${EIDOS_OVERLAYS}
    LINK_SOURCES ${BW_SDK_SOURCES} ${_bw2_engine} ${_bw2_audio} ${_game} ${_bw2_boot_port} ${_asm} ${_bw2_window}
    ARM9_STUBS)
# A stub is for what the game has and this build has not.  One with a name of
# the port would take the place of the port's own function without a word.
file(STRINGS ${CMAKE_BINARY_DIR}/ovl/boot/ovl_arm9_stubs.c _port_stubs REGEX "^void (bw|eidos)_")
if(_port_stubs)
    list(JOIN _port_stubs "\n  " _port_stubs)
    message(FATAL_ERROR "games/bw2: patches call port functions no source of this build has:\n  ${_port_stubs}")
endif()
# Nor for a function whose place nobody knows: a patch that calls a static of
# the game's file, or a file without the symbols line of what it calls.  The
# four named here are only called by wrappers nothing uses, and by the voice
# chat.
file(STRINGS ${CMAKE_BINARY_DIR}/ovl/boot/ovl_arm9_stubs.c _port_stubs REGEX "bw_ovl_arm9_stub.0x00000000u")
list(FILTER _port_stubs EXCLUDE REGEX
    "INTRUDE_FIELD_TaskEdgeBlock|SCRCMD_MMDL_ICA_WaitTask|EVENT_RESEARCH_RADAR_ReportTaskMain|countLeadingZeros")
if(_port_stubs)
    list(JOIN _port_stubs "\n  " _port_stubs)
    message(FATAL_ERROR "games/bw2: calls of functions whose place is not known:\n  ${_port_stubs}")
endif()
if(WIN32)
    target_link_options(eidos_bw2 PRIVATE "-Wl,--disable-dynamicbase"
        "-Wl,--disable-reloc-section"       # (never moved, so its table of moves is only size)
        "-Wl,-Map,${CMAKE_BINARY_DIR}/eidos_bw2.map")
    add_custom_command(TARGET eidos_bw2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DOBJDUMP=${CMAKE_OBJDUMP} -DEXE=$<TARGET_FILE:eidos_bw2>
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_image.cmake
        COMMENT "Checking the program ends below the DS memory")
    # (no room for it in the program: sdk/sun_data.c)
    add_custom_command(TARGET eidos_bw2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/assets/battle-sun.dat $<TARGET_FILE_DIR:eidos_bw2>)
endif()
# (Black's patches name the port's headers, sdk/)
target_include_directories(boot_ovl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sdk ${_bw2}/ov)
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    bw2_wasm_layout("${_bw2_native_layout}" ${BW_SDK_SOURCES} ${_bw2_engine} ${_bw2_audio} ${_bw2_window}
        ${CMAKE_CURRENT_SOURCE_DIR}/sdk/game_options.c
        ${_bw2}/boot.c ${_bw2}/live.c ${_bw2}/live_field.c ${_bw2}/debug.c ${_bw2}/readlog.c ${_bw2}/heap_room.c ${_bw2}/difficulty.c ${_port_wrappers})
    bw2_wasm_module(eidos_bw2)
elseif(VITA)
    bw2_vita_layout("${_bw2_native_layout}" ${BW_SDK_SOURCES} ${_bw2_engine} ${_bw2_audio} ${_bw2_window}
        ${CMAKE_CURRENT_SOURCE_DIR}/sdk/game_options.c ${_e}/boot/vita.c
        ${_bw2}/boot.c ${_bw2}/live.c ${_bw2}/live_field.c ${_bw2}/debug.c ${_bw2}/readlog.c ${_port_wrappers})
    include(${_bw2}/vita_program.cmake)
endif()
