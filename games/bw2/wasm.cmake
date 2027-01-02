#
# games/bw2/wasm.cmake -- what games/bw2/build.cmake adds when it builds the
# wasm32 module of the 64-bit programs (tools/build64.py --game bw2;
# docs/lp64.md).  The same parts for Black are in CMakeLists.txt.
#

# The DS's layout of a 64-bit member (sdk/wasm_layout.h), for every source.
add_compile_options("SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/sdk/wasm_layout.h" -Wno-pragma-pack)

# A function's first machine words, which the game's cartridge check reads
# (games/bw2/cartridge_check.c): a module's functions are not in its memory.
add_compile_options("-DBW_CODE_WORDS(function)=bw2_code_words()")

# bw2_wasm_layout(<files that hand structs to SDL and the C library> <the port's sources>...)
# The first keep the C library's own layout; for the others its headers come
# before the DS's.  The game's own units have neither.
# (-fpack-struct: what a header's #pragma pack() goes back to.)
function(bw2_wasm_layout native)
    target_compile_options(boot_ovl PRIVATE -fpack-struct=4)
    set_property(SOURCE ${native} APPEND PROPERTY COMPILE_DEFINITIONS BW_WASM_NATIVE_LAYOUT=1)
    set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_DEFINITIONS BW_WASM_PORT_SOURCE=1)
endfunction()

# bw2_wasm_module(<target>): the link of the module the host program runs.
# The module's own data starts at 128 MiB, above the DS's addresses
# (sdk/host_vm.c).  What it calls of SDL3 and OpenGL stays an import, which
# the host answers.  tools/wasm_sigfix.py makes a call with another prototype
# than its function's work as on the DS.
function(bw2_wasm_module target)
    set_target_properties(${target} PROPERTIES SUFFIX ".wasm")
    target_link_options(${target} PRIVATE
        "-Wl,--global-base=134217728"
        "-Wl,--initial-memory=268435456"
        "-Wl,--max-memory=2147483648"
        "-Wl,-z,stack-size=8388608"
        "-Wl,--import-undefined"
        "-Wl,--export=__stack_pointer"
        "-Wl,--export=__wrap_malloc"
        "-Wl,--export=__wrap_free"
        "-Wl,--no-gc-sections"
        "-Wl,-Map,${CMAKE_BINARY_DIR}/${target}.map")
    # the heap and the shared streams behind the host's lock
    target_sources(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sdk/wasm_heap.c)
    set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/sdk/wasm_heap.c APPEND PROPERTY
        COMPILE_DEFINITIONS BW_WASM_PORT_SOURCE=1)
    foreach(_f malloc calloc realloc free posix_memalign aligned_alloc nanosleep
               fopen fclose vfprintf fputs fputc fflush)
        target_link_options(${target} PRIVATE "-Wl,--wrap=${_f}")
    endforeach()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/wasm_sigfix.py
                $<TARGET_FILE:${target}> -o $<TARGET_FILE:${target}>
        VERBATIM)
endfunction()
