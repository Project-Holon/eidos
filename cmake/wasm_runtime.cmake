# cmake/wasm_runtime.cmake -- the runtime in the program: include it with
# EIDOS_WASM_LIB naming the library that has sdk/mod_wasm.c.
#
# The wasm runtime code mods run in (docs/mod-code-wasm.md): WAMR, fetched
# and checked by tools/fetch_wamr.py into the user's local data folder.
# Without it the port builds and runs; a wasm mod is refused with a message.
if(DEFINED ENV{EIDOS_WAMR_CACHE})
    file(TO_CMAKE_PATH "$ENV{EIDOS_WAMR_CACHE}" _eidos_wamr_home)
elseif(WIN32)
    file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/eidos/wamr" _eidos_wamr_home)
elseif(APPLE)
    set(_eidos_wamr_home "$ENV{HOME}/Library/Caches/eidos/wamr")
elseif(DEFINED ENV{XDG_CACHE_HOME})
    set(_eidos_wamr_home "$ENV{XDG_CACHE_HOME}/eidos/wamr")
else()
    set(_eidos_wamr_home "$ENV{HOME}/.cache/eidos/wamr")
endif()
set(EIDOS_WAMR_ROOT "${_eidos_wamr_home}/wasm-micro-runtime-WAMR-2.2.0" CACHE PATH
    "WAMR 2.2.0 source folder (tools/fetch_wamr.py)")
option(EIDOS_WASM "Build the wasm code-mod runtime when WAMR is present" ON)
if(EIDOS_WASM AND EXISTS "${EIDOS_WAMR_ROOT}/build-scripts/runtime_lib.cmake")
    # The port grows every module's memory by a page (sdk/mod_wasm.c); a
    # tree without fetch_wamr.py's memory change would refuse modules that
    # never grow their memory.
    file(STRINGS "${EIDOS_WAMR_ROOT}/core/iwasm/interpreter/wasm_loader.c"
         _eidos_wamr_keep LIMIT_COUNT 1 REGEX "eidos: the port grows every module")
    if(NOT _eidos_wamr_keep)
        message(FATAL_ERROR "${EIDOS_WAMR_ROOT} lacks the memory change: "
                "run python tools/fetch_wamr.py again")
    endif()
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/wamr ${CMAKE_BINARY_DIR}/wamr)
    target_link_libraries(${EIDOS_WASM_LIB} PUBLIC eidos_wamr)
    set_property(SOURCE ${CMAKE_CURRENT_LIST_DIR}/../sdk/mod_wasm.c APPEND PROPERTY
        COMPILE_DEFINITIONS EIDOS_HAVE_WAMR=1)
    message(STATUS "eidos: wasm code mods on (${EIDOS_WAMR_ROOT})")
else()
    message(STATUS "eidos: wasm code mods off (run tools/fetch_wamr.py)")
endif()
