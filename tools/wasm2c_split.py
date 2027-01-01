#!/usr/bin/env python3
"""wasm2c_split.py -- wasm2c's table wrappers in files of their own.

    wasm2c_split.py BUILD_DIR PARTS [NAME]

wasm2c writes, for each entry of the module's function table, a static
wrapper (wrap_*) that the table points at, all of them into game_0.c.  The
game's table has 53,000 entries (--fpcast-emu makes a function for each),
and one compiler took 22 minutes over them, while every other file was done
in seconds.  This moves them to game_w0.c to game_w<PARTS - 1>.c: the same
functions, compiled with the same flags, so the table can be built on every
core.  game_0.c keeps their declarations.  NAME is the module's own, "game"
when not given (host/CMakeLists.txt).  Standard library only.
"""

import os
import re
import sys

HEAD = re.compile(r"^static (\w+) (wrap_\w+)\(")
# The wrappers were static; nothing outside the program may see them now
# (a phone's game is a shared library).  Windows has no such attribute.
HIDE = ("#if defined(__ELF__) || defined(__APPLE__)\n"
        "#pragma GCC visibility push(hidden)\n#endif\n")
SHOW = ("#if defined(__ELF__) || defined(__APPLE__)\n"
        "#pragma GCC visibility pop\n#endif\n")


def write(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def main():
    if len(sys.argv) not in (3, 4) or int(sys.argv[2]) < 1:
        sys.exit(__doc__)
    folder, parts = sys.argv[1], int(sys.argv[2])
    name = sys.argv[3] if len(sys.argv) == 4 else "game"
    path = os.path.join(folder, name + "_0.c")
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    rest, wraps, decls = [], [], []
    at = None                           # where the first wrapper stood
    i = 0
    while i < len(lines):
        if not HEAD.match(lines[i]):
            rest.append(lines[i])
            i += 1
            continue
        end = lines.index("}", i)
        body = lines[i:end + 1]
        k = next(n for n, line in enumerate(body) if line.rstrip().endswith("{"))
        sign = " ".join(line.strip() for line in body[:k + 1])
        decls.append(sign[len("static "):].rstrip()[:-1].rstrip() + ";")
        wraps.append("\n".join([body[0][len("static "):]] + body[1:]) + "\n")
        if at is None:
            at = len(rest)
        i = end + 1
    if not wraps:
        sys.exit("wasm2c_split: no wrap_ functions in %s (a new wasm2c?)" % path)
    per = (len(wraps) + parts - 1) // parts
    for n in range(parts):
        write(os.path.join(folder, "%s_w%d.c" % (name, n)),
              '/* tools/wasm2c_split.py */\n#include "%s-impl.h"\n' % name + HIDE
              + "\n".join(decls[n * per:(n + 1) * per]) + "\n"
              + "".join(wraps[n * per:(n + 1) * per]) + SHOW)
    rest[at:at] = [HIDE + "\n".join(decls) + "\n" + SHOW]
    write(path, "\n".join(rest))
    print("wasm2c_split: %d wrappers in %d files" % (len(wraps), parts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
