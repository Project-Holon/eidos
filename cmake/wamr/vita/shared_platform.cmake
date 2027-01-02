# cmake/wamr/vita/shared_platform.cmake -- WAMR's platform layer for the PS
# Vita (cmake/wamr/CMakeLists.txt sets SHARED_PLATFORM_CONFIG to this file):
# memory from the C library's heap, its threads for the locks, the port's
# clock.  A Vita program cannot map pages of its own, and the interpreter
# needs none.

set(PLATFORM_SHARED_DIR ${CMAKE_CURRENT_LIST_DIR})

add_definitions(-DBH_PLATFORM_EIDOS_VITA)

include_directories(${PLATFORM_SHARED_DIR})
include_directories(${SHARED_DIR}/platform/include)

include(${SHARED_DIR}/platform/common/memory/platform_api_memory.cmake)

set(PLATFORM_SHARED_SOURCE ${PLATFORM_SHARED_DIR}/vita_platform.c
    ${PLATFORM_COMMON_MEMORY_SOURCE})
