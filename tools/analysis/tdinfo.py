#!/usr/bin/env python3
"""Decode the Turbo Debugger (TDINFO, magic 52FB) symbols appended to a DOS EXE.

Read-only: the executable is parsed, never run.
Usage: tdinfo.py FILE.EXE [name-substring ...]
"""
import struct
import sys

SYMBOL = struct.Struct("<HHHHB")


def load(path):
    data = open(path, "rb").read()
    if data[:2] != b"MZ":
        raise ValueError("not an MZ executable")
    last, pages, _, header_paragraphs = struct.unpack_from("<4H", data, 2)
    end = pages * 512 - (512 - last if last else 0)
    header = header_paragraphs * 16
    debug = data[end:]
    magic, version, pool = struct.unpack_from("<HHI", debug)
    if magic != 0x52FB:
        raise ValueError("no TDINFO block")
    names_count, types, members, symbols, global_symbols = struct.unpack_from("<5H", debug, 8)
    names = debug[len(debug) - pool:].split(b"\0")
    names = [""] + [n.decode("latin1") for n in names]
    # The extended header length is stored nowhere we rely on: locate the symbol
    # table as the first offset where every record is plausible.
    def plausible(offset):
        good = 0
        for i in range(symbols):
            name, _type, off, seg, cls = SYMBOL.unpack_from(debug, offset + i * SYMBOL.size)
            if name > names_count or (seg * 16 + off) > 0xA0000:
                return False
            good += name != 0
        return good >= symbols * 0.95
    table = next((o for o in range(0x20, 0x200) if plausible(o)), None)
    if table is None:
        raise ValueError("symbol table not found")
    result = []
    for i in range(symbols):
        name, type_, off, seg, cls = SYMBOL.unpack_from(debug, table + i * SYMBOL.size)
        result.append((names[name], seg, off, cls, type_))
    return {"data": data, "header": header, "end": end, "version": version, "table": table,
            "symbols": result, "globals": global_symbols}


def main():
    info = load(sys.argv[1])
    wanted = [w.lower() for w in sys.argv[2:]]
    print(f"; TDINFO {info['version']:04x}, table +{info['table']:#x}, {len(info['symbols'])} symbols")
    for name, seg, off, cls, type_ in sorted(info["symbols"], key=lambda s: (s[1], s[2])):
        if not wanted or any(w in name.lower() for w in wanted):
            print(f"{seg:04x}:{off:04x} file={info['header'] + seg * 16 + off:#07x} class={cls:02x} type={type_:04x} {name}")


if __name__ == "__main__":
    main()
