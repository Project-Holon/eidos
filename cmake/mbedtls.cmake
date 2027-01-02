# cmake/mbedtls.cmake -- include it after the library `eidos`, with
# EIDOS_NET_SOURCE naming the sdk/mod_net.c that is built.
#
# TLS for the multiplayer relay (docs/multiplayer.md, "TLS"): Mbed TLS 3.6,
# fetched and checked by tools/fetch_mbedtls.py into the user's local data
# folder.  Without it the port builds and runs; a tls:// relay is refused
# with a message.
if(DEFINED ENV{EIDOS_MBEDTLS_CACHE})
    file(TO_CMAKE_PATH "$ENV{EIDOS_MBEDTLS_CACHE}" _eidos_mbedtls_home)
elseif(WIN32)
    file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/eidos/mbedtls" _eidos_mbedtls_home)
elseif(APPLE)
    set(_eidos_mbedtls_home "$ENV{HOME}/Library/Caches/eidos/mbedtls")
elseif(DEFINED ENV{XDG_CACHE_HOME})
    set(_eidos_mbedtls_home "$ENV{XDG_CACHE_HOME}/eidos/mbedtls")
else()
    set(_eidos_mbedtls_home "$ENV{HOME}/.cache/eidos/mbedtls")
endif()
set(EIDOS_MBEDTLS_ROOT "${_eidos_mbedtls_home}/mbedtls-3.6.7" CACHE PATH
    "Mbed TLS 3.6.7 source folder (tools/fetch_mbedtls.py)")
option(EIDOS_TLS "Build TLS for the relay when Mbed TLS is present" ON)
if(EIDOS_TLS AND EXISTS "${EIDOS_MBEDTLS_ROOT}/library/ssl_tls.c")
    set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
    set(GEN_FILES OFF CACHE BOOL "" FORCE)
    set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
    set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
    add_subdirectory(${EIDOS_MBEDTLS_ROOT} ${CMAKE_BINARY_DIR}/mbedtls EXCLUDE_FROM_ALL)
    if(CMAKE_SYSTEM_NAME STREQUAL "WASI" OR VITA)
        # no platform entropy or sockets there (cmake/mbedtls_wasm.h,
        # cmake/mbedtls_vita.h: the Vita's generator, through sdk/mod_net.c)
        if(VITA)
            target_compile_definitions(mbedcrypto PUBLIC
                "MBEDTLS_USER_CONFIG_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/cmake/mbedtls_vita.h\"")
        else()
            target_compile_definitions(mbedcrypto PUBLIC
                "MBEDTLS_USER_CONFIG_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/cmake/mbedtls_wasm.h\"")
        endif()
        # The C library's headers before sdk/wasm_layout.h's pack(4), as for
        # the port's own files; its structs get the layout sdk/mod_net.c sees
        foreach(_t mbedcrypto mbedx509 mbedtls everest p256m)
            if(TARGET ${_t})
                target_compile_definitions(${_t} PRIVATE BW_WASM_PORT_SOURCE=1)
            endif()
        endforeach()
    endif()
    target_link_libraries(eidos PUBLIC mbedtls mbedx509 mbedcrypto)
    set_property(SOURCE ${EIDOS_NET_SOURCE} APPEND PROPERTY
        COMPILE_DEFINITIONS EIDOS_HAVE_TLS=1)
    message(STATUS "eidos: TLS for the relay on (${EIDOS_MBEDTLS_ROOT})")
else()
    message(STATUS "eidos: TLS for the relay off (run tools/fetch_mbedtls.py)")
endif()
