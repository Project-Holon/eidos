# cmake/shade_sources.cmake -- light and shade on the battle's sprites (engine/world/shade, docs/sprite-shading.md).
#
# The builder and the reader are part of the eidos library.  The recipes are text; tools/shade_recipes.py packs them into
# a header of the build folder, with the stamp of everything a player's stored sheets depend on.
set(_shade ${CMAKE_CURRENT_SOURCE_DIR}/engine/world/shade)
set(EIDOS_SHADE_SOURCES
    ${_shade}/figure.c              # the maps of a sprite
    ${_shade}/light.c               # one direction of the light
    ${_shade}/soft.c                # one light rule for a whole Pokemon
    ${_shade}/limb.c                # arms and legs in light
    ${_shade}/people.c              # trainers, laid apart into parts
    ${_shade}/glow.c                # flames and lamps
    ${_shade}/sprite.c              # the game's files, the recipes
    ${_shade}/num.c                 # sin and the like, the same everywhere
    ${_shade}/make.c                # a sheet from its recipe
    ${_shade}/record.c              # a finished sheet, packed
    ${_shade}/pose.c                # the light on a figure that has moved
    ${_shade}/poses.c               # the poses of a sheet's animations
    ${_shade}/mosaic.c              # the game's mosaic
    ${_shade}/sun_shade.c           # a Pokemon's light and shade for any place of the sun
    ${_shade}/sun_sheet.c           # ... out of assets/battle-sun.dat
    ${_shade}/reader.c)             # a finished sheet, drawn
set(_shade_stamped ${EIDOS_SHADE_SOURCES} ${_shade}/figure.h ${_shade}/people.h ${_shade}/soft.h ${_shade}/num.h ${_shade}/record.h
    ${_shade}/shade.h)
list(REMOVE_ITEM _shade_stamped ${_shade}/reader.c ${_shade}/sun_shade.c ${_shade}/sun_sheet.c ${_shade}/mosaic.c ${_shade}/pose.c ${_shade}/poses.c)
set(_shade_out ${CMAKE_CURRENT_BINARY_DIR}/shade_recipes/shade_recipes.inc)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/shade_recipes)
add_custom_command(
    OUTPUT ${_shade_out}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/shade_recipes.py ${_shade_out}
            ${_shade}/recipes.txt ${_shade}/people.txt ${_shade}/sums.txt ${_shade_stamped}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/shade_recipes.py ${_shade}/recipes.txt ${_shade}/people.txt
            ${_shade}/sums.txt ${_shade_stamped}
    COMMENT "The shading recipes" VERBATIM)
set_source_files_properties(${_shade}/make.c ${_shade}/record.c PROPERTIES
    OBJECT_DEPENDS ${_shade_out}
    INCLUDE_DIRECTORIES ${CMAKE_CURRENT_BINARY_DIR}/shade_recipes)
# The same result on every machine: no multiply-add in one step, and on a 32-bit PC no x87 (as engine/audio).
if(NOT MSVC)
    set(_shade_flags "-ffp-contract=off")
    if(CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "86|AMD64|x86")
        list(APPEND _shade_flags "-msse2" "-mfpmath=sse")
    endif()
    set_source_files_properties(${EIDOS_SHADE_SOURCES} PROPERTIES COMPILE_OPTIONS "${_shade_flags}")
endif()
