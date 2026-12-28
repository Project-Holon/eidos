#!/usr/bin/env python3
"""shade_recipes.py -- the shading recipes, packed for the program.

  python tools/shade_recipes.py OUT.inc RECIPES PEOPLE SUMS SOURCE...

RECIPES and PEOPLE are the text files of engine/world/shade; SUMS says, for each of their lines, the sum of the sprite's
files it was drawn for, the work space it takes and the sum of its palette (test_shade with SUMS=1); the second line for
a sprite belongs to the second recipe for it, drawn for another game's picture.  SOURCE: the files of the builder, for the
stamp: a change in any of them, or in a recipe, makes a player's stored sheets old.  The text goes in as one deflate
stream, about 70 KB.  OUT is written only when it changes.
"""
import hashlib
import sys
import zlib


def lines(path):
    with open(path, encoding="ascii") as f:         # (universal newlines: a checkout may have either)
        return [x.rstrip("\n") for x in f if x.strip()]


def main():
    out, recipes, people, sums, *sources = sys.argv[1:]
    known = {}
    for x in lines(sums):
        if not x.startswith("#"):
            kind, num, back, female, value, space, colours = x.split()
            known.setdefault((int(kind), int(num), int(back), int(female)), []).append((value, int(space), colours))
    text, rows = b"", []
    for kind, path in ((0, recipes), (1, people)):
        for x in lines(path):
            w = x.split(" ", 4)
            who = (0, int(w[2]), int(w[1]), int(w[3])) if kind == 0 else (1, int(w[2]), int(w[1]), 0)
            of = known.get(who, [])
            value, space, colours = of.pop(0) if of else ("0", 65536, "0")
            if space % 64 != 0:
                sys.exit("shade_recipes.py: %s: a work space that is not a multiple of 64 KB" % (who,))
            still = kind == 0 and int(w[4].split(" ", 1)[0]) >= 7         # (the engine)
            rows.append("    { 0x%sull, 0x%su, %d, %d, %d, %d, %d, %d, %d }," % (value, colours, who[1], len(x), space // 64, kind, who[2], who[3], still))
            text += x.encode("ascii") + b"\n"
    if len(set(r for r in rows)) != len(rows):
        sys.exit("shade_recipes.py: two recipes for one sheet")
    pack = zlib.compressobj(9, zlib.DEFLATED, -15)
    body = pack.compress(text) + pack.flush()
    stamp = hashlib.sha256()
    for path in [recipes, people, sums, *sources]:
        with open(path, "rb") as f:
            stamp.update(hashlib.sha256(f.read().replace(b"\r\n", b"\n")).digest())
    o = ["/* Made by tools/shade_recipes.py: do not edit. */",
         "#define SHADE_STAMP 0x%sull" % stamp.hexdigest()[:16],
         "#ifdef SHADE_RECIPES",
         "#define SHADE_RECIPE_COUNT %du" % len(rows),
         "#define SHADE_TEXT_SIZE %du" % len(text),
         "typedef struct ShadeRecipe { u64 sum; u32 colours; u16 num, size, space; u8 kind, back : 1, female : 1, still : 1; } ShadeRecipe;",
         "static const ShadeRecipe k_shade_recipes[SHADE_RECIPE_COUNT] = {", *rows, "};",
         "static const u8 k_shade_text[%d] = {" % len(body)]
    o += ["    " + ",".join(map(str, body[i:i + 32])) + "," for i in range(0, len(body), 32)]
    o += ["};", "#endif", ""]
    new = "\n".join(o)
    try:
        with open(out, encoding="ascii") as f:
            if f.read() == new:
                return
    except OSError:
        pass
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write(new)


if __name__ == "__main__":
    main()
