#!/usr/bin/env python3
"""Compare the code of two episodes function by function, ignoring relocated addresses.
Usage: byte_compare.py A.EXE B.EXE
Prints functions whose instructions differ and every changed operand that no address shift explains."""
import collections
import sys

from capstone import CS_ARCH_X86, CS_MODE_16, Cs

import tdinfo


def functions(info):
    dgroup = next(seg for name, seg, *_ in info["symbols"] if name == "_objs")
    starts = sorted({(seg * 16 + off, seg, off, name) for name, seg, off, cls, _ in info["symbols"]
                     if cls == 0 and seg < dgroup and name.startswith("_")})
    result = {}
    for entry, following in zip(starts, starts[1:] + [(dgroup * 16, 0, 0, "")]):
        if following[0] > entry[0]:
            result[entry[3]] = (info["data"][info["header"] + entry[0]:info["header"] + following[0]], entry[2])
    return result


def main():
    a, b = (functions(tdinfo.load(p)) for p in sys.argv[1:3])
    print("only one side:", sorted(set(a) ^ set(b)))
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    shifts, pending = collections.Counter(), []
    for name in a:
        if name not in b:
            continue
        ia, ib = (list(md.disasm_lite(*f[name])) for f in (a, b))
        if len(ia) != len(ib) or any(x[2] != y[2] for x, y in zip(ia, ib)):
            print(f"instructions differ: {name} ({len(a[name][0])} / {len(b[name][0])} bytes)")
            continue
        for x, y in zip(ia, ib):
            if x[3] != y[3] and not x[2].startswith(("j", "call", "loop")):
                for p, q in zip(x[3].replace("[", " ").replace("]", " ").replace(",", " ").split(),
                                y[3].replace("[", " ").replace("]", " ").replace(",", " ").split()):
                    if p != q:
                        try:
                            delta = int(q, 0) - int(p, 0)
                        except ValueError:
                            delta = None
                        shifts[delta] += 1
                        pending.append((delta, name, hex(x[0]), f"{x[2]} {x[3]}", y[3]))
    print(shifts.most_common(40))
    for item in pending:
        if item[0] is None or shifts[item[0]] < 8:
            print(*item)


if __name__ == "__main__":
    main()
