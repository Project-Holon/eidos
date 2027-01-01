#!/usr/bin/env python3
"""sun_data.py -- assets/battle-sun.dat as a C file, for a program that has it built in.

  python tools/sun_data.py IN.dat OUT.c

The words are the file's bytes on a little-endian machine, which every platform of eidos is.
"""
import struct
import sys


def main():
    source, out = sys.argv[1:]
    with open(source, "rb") as f:
        data = f.read()
    words = struct.unpack("<%dI" % ((len(data) + 3) // 4), data + b"\0" * (-len(data) % 4))
    with open(out, "w", newline="\n") as f:
        f.write("/* Made by tools/sun_data.py: do not edit. */\n#include \"sun_words.h\"\n")
        f.write("const unsigned eidos_sun_size = %du;\nconst unsigned eidos_sun_words[%d] = {\n" % (len(data), len(words)))
        for i in range(0, len(words), 16):
            f.write(",".join("0x%xu" % w for w in words[i:i + 16]) + ",\n")
        f.write("};\n")


if __name__ == "__main__":
    main()
