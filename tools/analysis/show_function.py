#!/usr/bin/env python3
"""Print named functions from DumpDecompiled.java output with Jill's structures resolved.

Usage: show_function.py EPISODE name [name ...]
Reads analysis/decompilation/jjfileN.{c,symbols.txt}.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2] / "analysis" / "decompilation"
OBJ = {0: "kind", 1: "x", 3: "y", 5: "xd", 7: "yd", 9: "xl", 11: "yl", 13: "state", 15: "substate",
       17: "statecount", 19: "counter", 21: "objflags", 23: "inside", 25: "inside_hi", 27: "info1", 29: "zaphold"}
PL = {0: "level", 2: "health", 4: "numinv", 6: "inv", 0x26: "score", 0x28: "score_hi", 0x2a: "ouched",
      0x2c: "oldscore", 0x2e: "oldscore_hi"}
VP = {"": "vpx", "2": "vpy", "4": "vpxl", "6": "vpyl", "8": "vpox", "10": "vpoy"}


def symbols(episode):
    table, dgroup = {}, 0
    for line in open(ROOT / f"jjfile{episode}.symbols.txt", encoding="utf-8"):
        if line.startswith(";"):
            continue
        fields = line.split()
        seg, off = (int(v, 16) for v in fields[0].split(":"))
        if fields[-1] == "_objs":
            dgroup = seg
        table.setdefault((seg, off), fields[-1])
    return dgroup, table


def prettify(text, episode):
    dgroup, table = symbols(episode)
    data = {off: name.lstrip("_") for (seg, off), name in table.items() if seg == dgroup}
    by_name = {name: off for off, name in data.items()}
    objs, info, pl, vpnames = by_name["objs"], by_name["info"], by_name["pl"], ("gamevp", "statvp", "cmdvp")
    seg = f"{0x1000 + dgroup:x}"
    text = re.sub(r"/\* WARNING.*?\*/\n?", "", text)
    text = text.replace("_objs", f"DAT_{seg}_{objs:04x}").replace("(undefined1 *)", "").replace("(undefined *)", "")
    text = re.sub(r"\(undefined[124] \*\)&|\(undefined[124]\)|\((?:u?int|u?long)\)", "", text)
    text = re.sub(r"\(u16 \*\)&", "", text)

    def address(value):
        value &= 0xFFFF
        if objs <= value < objs + 31 and value - objs in OBJ:
            return ("o0", OBJ[value - objs])
        return None

    # objs[expr].field
    def indexed(m):
        off = int(m.group(1), 16) if m.group(1) else int(m.group(1) or "0", 16)
        field = address(off)
        return f"objs[{m.group(2)}].{field[1]}" if field else m.group(0)
    text = re.sub(rf"\*\([\w ]+\*+\)\(\(?&?DAT_{seg}_([0-9a-f]{{4}})\)? \+ (\(?[\w\- +]+\)?) \* 0x1f\)", indexed, text)
    text = re.sub(rf"\(&DAT_{seg}_([0-9a-f]{{4}})\)\[(\(?[\w\- +]+\)?) \* 0x1f\]", indexed, text)

    def negative(m):
        value = (0x10000 - int(m.group(2), 16)) & 0xFFFF
        field = address(value)
        return f"objs[{m.group(1)}].{field[1]}" if field else m.group(0)
    text = re.sub(r"\*\([\w ]+\*+\)\((\(?[\w\- +]+?\)?) \* 0x1f \+ -0x([0-9a-f]+)\)", negative, text)

    def scalar(m):
        value = int(m.group(1), 16)
        field = address(value)
        if field:
            return f"objs[0].{field[1]}"
        if pl <= value < pl + 70 and value - pl in PL:
            return "pl." + PL[value - pl]
        if value in data:
            return data[value]
        near = max((o for o in data if o <= value), default=None)
        return f"{data[near]}+{value - near:#x}" if near is not None and value - near < 0x100 else m.group(0)
    text = re.sub(rf"&?DAT_{seg}_([0-9a-f]{{4}})", scalar, text)

    def table8(m):
        value = 0x10000 - int(m.group(2), 16)
        rel = value - info
        return f"info[{m.group(1)}].{ {0: 'sh', 2: 'flags', 4: 'name', 6: 'name_hi'}[rel]}" if rel in (0, 2, 4, 6) else m.group(0)
    text = re.sub(r"\*\([\w ]+\*+\)\((.{1,80}?) \* 8 \+ -0x([0-9a-f]+)\)", table8, text)
    text = re.sub(r"\*\([\w ]+\*+\)\((.{1,80}?) \* 8 \+ 0x([0-9a-f]+)\)",
                  lambda m: f"info[{m.group(1)}].{ {0: 'sh', 2: 'flags', 4: 'name', 6: 'name_hi'}[int(m.group(2), 16) - info]}"
                  if int(m.group(2), 16) - info in (0, 2, 4, 6) else m.group(0), text)

    # objs[n].field reached as "* 0x1f + 0xNNNN" (positive) or "objs[0].x + n * 0x1f" (address of a field)
    text = re.sub(r"\*\([\w ]+\*+\)\((\(?[\w\- +]+?\)?) \* 0x1f \+ 0x([0-9a-f]+)\)",
                  lambda m: f"objs[{m.group(1)}].{address(int(m.group(2), 16))[1]}" if address(int(m.group(2), 16)) else m.group(0), text)
    text = re.sub(r"\(objs\[0\]\.(\w+) \+ (\(?[\w\- +]+?\)?) \* 0x1f\)", r"&objs[\2].\1", text)
    text = text.replace(f"0x{0x1000 + dgroup:x}", "DGROUP")
    text = re.sub(r"\n\s*\n", "\n", text)
    text = re.sub(r"\n  (?:u?int|u?long|undefined\d?|u16|char|byte|bool|ushort)\s+\*?\w+(?: \[\d+\])?;", "", text)
    text = re.sub(r"\b_(?=[a-z])", "", text)
    return text


def functions(episode):
    raw = open(ROOT / f"jjfile{episode}.c", encoding="utf-8").read()
    return {m.group(1).lstrip("_"): m.group(0)
            for m in re.finditer(r"//==== (\S+) @.*?(?=//==== |\Z)", raw, re.S)}


if __name__ == "__main__":
    ep = int(sys.argv[1])
    parts = functions(ep)
    for name in sys.argv[2:]:
        print(prettify(parts.get(name, f"// {name}: not found\n"), ep).strip())
