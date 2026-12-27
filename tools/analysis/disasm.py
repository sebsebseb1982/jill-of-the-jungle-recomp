#!/usr/bin/env python3
"""Disassemble a named function. Usage: disasm.py FILE.EXE _name [start-hex [end-hex]]"""
import sys

from capstone import CS_ARCH_X86, CS_MODE_16, Cs

import tdinfo


def main():
    info = tdinfo.load(sys.argv[1])
    code = sorted({(s[1], s[2]) for s in info["symbols"] if s[3] == 0})
    dgroup = next(s[1] for s in info["symbols"] if s[0] == "_objs")
    data = {s[2]: s[0] for s in info["symbols"] if s[1] == dgroup}
    names = {(s[1], s[2]): s[0] for s in info["symbols"] if s[3] == 0}
    seg, off = next((s[1], s[2]) for s in info["symbols"] if s[0] == sys.argv[2])
    end = min((o for s, o in code if s == seg and o > off), default=off + 0x400)
    if len(sys.argv) > 3:
        off = int(sys.argv[3], 16)
    if len(sys.argv) > 4:
        end = int(sys.argv[4], 16)
    base = info["header"] + seg * 16
    for i in Cs(CS_ARCH_X86, CS_MODE_16).disasm(info["data"][base + off:base + end], off):
        note = ""
        if i.mnemonic == "lcall":
            s, o = (int(v, 0) for v in i.op_str.split(","))
            note = names.get((s, o), "")
        elif "[0x" in i.op_str:
            note = data.get(int(i.op_str.split("[")[1].split("]")[0], 16), "")
        print(f"{i.address:04x} {i.mnemonic} {i.op_str}" + (f"  ; {note}" if note else ""))


if __name__ == "__main__":
    main()
