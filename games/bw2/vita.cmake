#
# games/bw2/vita.cmake -- what games/bw2/build.cmake adds when it builds the
# PS Vita's program of Black 2 and White 2, the second one in eidos' package
# (engine/boot/pairs.c; docs/consoles.md).  The same parts for Black are in
# CMakeLists.txt, where each is explained.
#

# The DS's layout of a 64-bit member, and its enums of 4 bytes.
add_compile_options("SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/sdk/wasm_layout.h" -Wno-pragma-pack -fno-short-enums)
add_link_options("LINKER:--no-enum-size-warning")

# (as in wasm.cmake: the functions' first words are not a cartridge's)
add_compile_options("-DBW_CODE_WORDS(function)=bw2_code_words()")

# bw2_vita_layout(<files that hand structs to SDL and the C library> <the port's sources>...), as bw2_wasm_layout
function(bw2_vita_layout native)
    target_compile_options(boot_ovl PRIVATE -fpack-struct=4)
    set_property(SOURCE ${native} APPEND PROPERTY COMPILE_DEFINITIONS BW_WASM_NATIVE_LAYOUT=1)
    set_property(SOURCE ${native} APPEND PROPERTY COMPILE_OPTIONS -fshort-enums)
    set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_DEFINITIONS BW_WASM_PORT_SOURCE=1)
endfunction()
