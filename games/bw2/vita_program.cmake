#
# games/bw2/vita_program.cmake -- the PS Vita's program of Black 2 and White 2:
# its libraries and its .self (vita.cmake has the compiler's part).
#

# What the program links.
target_link_libraries(eidos PUBLIC kubridge_stub SceVshBridge_stub)
target_link_libraries(eidos_window PUBLIC vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub
    SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceAppMgr_stub SceCommonDialog_stub SceIme_stub SceNet_stub
    SceNetCtl_stub SceSysmodule_stub SceLibKernel_stub SceSblSsMgr_stub stdc++ m)
target_link_libraries(eidos_bw2 PRIVATE ScePower_stub SceSysmem_stub)
# VitaSDK's libdl, for the mod loader, after the library that calls it
target_link_libraries(eidos PUBLIC dl SceSblSsMgr_stub)
target_link_options(eidos_bw2 PRIVATE "-Wl,--defsym=__sce_headroom=0x10000" "-Wl,-Map,${CMAKE_BINARY_DIR}/eidos_bw2.map")
set(CMAKE_C_STANDARD_LIBRARIES "${CMAKE_C_STANDARD_LIBRARIES} -lSceSblSsMgr_stub")

# The numbers for the light on the battle's Pokemon, in the program (sdk/sun_data.c).
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/sun_words.c
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/sun_data.py
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/battle-sun.dat ${CMAKE_BINARY_DIR}/sun_words.c
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/battle-sun.dat ${CMAKE_CURRENT_SOURCE_DIR}/tools/sun_data.py)
target_sources(eidos_bw2 PRIVATE ${CMAKE_BINARY_DIR}/sun_words.c)
target_include_directories(eidos_bw2 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/sdk/sun_data.c APPEND PROPERTY COMPILE_DEFINITIONS EIDOS_SUN_BUILT_IN=1)

# eidos_bw2.self, which CMakeLists.txt puts into the package as bw2.bin
# (EIDOS_VITA_BW2).
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
vita_create_self(eidos_bw2.self eidos_bw2 UNSAFE)
