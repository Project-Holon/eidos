#!/usr/bin/env python3
"""wasm_weakcheck.py -- find the weak functions that a wrong prototype makes absent.

    wasm_weakcheck.py MODULE.wasm OBJECT_DIR...

The sdk and the interface declare many game functions weak and ask
"if (NAME != NULL)" before they call one.  In a wasm link a function's type
is a part of it: when an object calls such a function with another type than
the definition's (void where the game returns u32 is enough), wasm-ld does not
bind its address there, the question is answered no, and the code behind it
is removed without an error.  (The egg moves of bw_mod_state.species_learns
and its mon_from_box were absent from every 64-bit build this way.)  A call
without the question is no fault: tools/wasm_sigfix.py adapts it.  An address
that is only compared is bound, but one call added later would unbind it, so
it is reported too.

Prints each weak, undefined function whose address an object takes with a
type that no definition of that name has, and exits with 1 if there is one.
The module needs its name section.  Standard library only.
"""

import os
import sys

import wasm_sigfix as W

WEAK, UNDEFINED, EXPLICIT_NAME = 0x01, 0x10, 0x40
TABLE_INDEX = {1, 2, 12, 18, 19, 24}                # R_WASM_TABLE_INDEX_*
WITH_ADDEND = {3, 4, 5, 8, 9, 11, 14, 15, 16, 17, 21, 22, 23, 25}
LETTER = {W.I32: "i32", W.I64: "i64", W.F32: "f32", W.F64: "f64"}


def shape(t):
    return "(%s) -> %s" % (", ".join(LETTER.get(p, "?") for p in t[0]),
                           ", ".join(LETTER.get(r, "?") for r in t[1]) or "void")


def imported_functions(b):
    """(name, type index) of each function import, in order."""
    out = []
    for sid, s, _, _ in W.sections(b):
        if sid != 2:
            continue
        n, k = W.leb(b, s)
        for _ in range(n):
            _, k = W.name(b, k)
            field, k = W.name(b, k)
            kind = b[k]
            k += 1
            if kind == 0:
                t, k = W.leb(b, k)
                out.append((field, t))
            elif kind in (1, 2):
                k += kind == 1
                flags, k = W.leb(b, k)
                _, k = W.leb(b, k)
                if flags & 1:
                    _, k = W.leb(b, k)
            elif kind == 3:
                k += 2
            elif kind == 4:
                _, k = W.leb(b, k + 1)
            else:
                raise ValueError("unknown import kind %d" % kind)
    return out


def weak_addresses(b):
    """(name, type) of each weak, undefined function whose address is taken."""
    types = W.parse(b)[0]
    imports = imported_functions(b)
    symbols, taken = [], set()
    for sid, s, e, _ in W.sections(b):
        if sid != 0:
            continue
        sec, k = W.name(b, s)
        if sec == "linking":
            _, k = W.leb(b, k)
            while k < e:
                sub = b[k]
                size, k = W.leb(b, k + 1)
                end = k + size
                if sub == 8:
                    n, k = W.leb(b, k)
                    for _ in range(n):
                        kind = b[k]
                        flags, k = W.leb(b, k + 1)
                        sym = None
                        if kind == 1:
                            _, k = W.name(b, k)
                            if not flags & UNDEFINED:
                                for _ in range(3):
                                    _, k = W.leb(b, k)
                        elif kind == 3:
                            _, k = W.leb(b, k)
                        else:
                            idx, k = W.leb(b, k)
                            nm = None
                            if not flags & UNDEFINED or flags & EXPLICIT_NAME:
                                nm, k = W.name(b, k)
                            if kind == 0 and flags & UNDEFINED and flags & WEAK:
                                sym = (nm or imports[idx][0], types[imports[idx][1]])
                        symbols.append(sym)
                k = end
        elif sec.startswith("reloc."):
            _, k = W.leb(b, k)
            n, k = W.leb(b, k)
            for _ in range(n):
                kind = b[k]
                _, k = W.leb(b, k + 1)
                idx, k = W.leb(b, k)
                if kind in WITH_ADDEND:
                    _, k = W.leb(b, k)
                if kind in TABLE_INDEX:
                    taken.add(idx)
    return [symbols[i] for i in sorted(taken) if i < len(symbols) and symbols[i]]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        types, func_types, n_imported, names, _ = W.parse(f.read())
    defined = {}
    for idx, nm in names.items():
        if idx >= n_imported:
            defined.setdefault(nm, []).append(types[func_types[idx]])
    read = checked = 0
    bad = []
    for top in sys.argv[2:]:
        for d, _, files in os.walk(top):
            for fn in sorted(files):
                if not fn.endswith((".obj", ".o")):
                    continue
                path = os.path.join(d, fn)
                with open(path, "rb") as f:
                    b = f.read()
                if b[:4] != b"\0asm":
                    continue
                read += 1
                for nm, t in weak_addresses(b):
                    checked += 1
                    if nm in defined and t not in defined[nm]:
                        bad.append((nm, t, defined[nm][0], os.path.relpath(path, top)))
    print("wasm_weakcheck: %d objects, %d weak functions asked for, %d with another type than the game's"
          % (read, checked, len(bad)))
    for nm, t, d, path in sorted(bad, key=lambda x: (x[0], x[3])):
        print("wasm_weakcheck: %s is %s in %s, the definition is %s: declare it as the game does"
              % (nm, shape(t), path, shape(d)), file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
