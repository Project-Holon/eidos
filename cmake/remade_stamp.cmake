# cmake/remade_stamp.cmake -- the stamp of the code that makes the remade
# models (engine/world): the SHA-256 of its sources, line ends apart.  The
# models' store (bmap_data.c, bmap_set_remade_store) holds models of one
# stamp, so an update that changes that code makes them again and any other
# update keeps them.
#
#   cmake -DFILES="a;b;..." -DOUT=file.h -P cmake/remade_stamp.cmake
#
# The header is written only when the stamp changes.
set(all "")
foreach(f IN LISTS FILES)
    file(READ "${f}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    string(SHA256 one "${text}")
    string(APPEND all "${one}")
endforeach()
string(SHA256 stamp "${all}")
set(text "#define EIDOS_REMADE_STAMP \"${stamp}\"\n")
set(old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL text)
    file(WRITE "${OUT}" "${text}")
endif()
