#!/usr/bin/env python3
"""Diff prettified functions between two episodes. Usage: diff_episodes.py A B [regex]"""
import difflib
import re
import sys

from show_function import functions, prettify


def normal(text, episode):
    text = prettify(text, episode)
    text = re.sub(r"//====.*", "", text)
    text = re.sub(r"\((?:[\w]+ )*\*+\)", "", text)
    text = re.sub(r"0x[0-9a-f]{3,4}(?=[,)])", "SEG", text)
    text = re.sub(r"0x[0-9a-f]{4}(?=;|\))", lambda m: m.group(0), text)
    text = re.sub(r"\bs_\w+?_2d(?:75|ca)_[0-9a-f]{4}\b", "STR", text)
    text = re.sub(r"\bshm_want\+0xa\b|\bDGROUP\b", "SEG", text)
    text = re.sub(r"DAT_2d(?:75|ca)_[0-9a-f]{4}", "DAT", text)
    names = {}
    text = re.sub(r"\b(?:[a-z]{1,4}Var\d+|local_\w+)\b", lambda m: names.setdefault(m.group(0), f"v{len(names)}"), text)
    text = re.sub(r"\s+", " ", text)
    return re.sub(r"([;{}])", r"\1\n", text).split("\n")


def main():
    a, b = int(sys.argv[1]), int(sys.argv[2])
    wanted = re.compile(sys.argv[3]) if len(sys.argv) > 3 else re.compile("")
    fa, fb = functions(a), functions(b)
    for name in fa:
        if name in fb and wanted.search(name):
            lines = [l for l in difflib.unified_diff(normal(fa[name], a), normal(fb[name], b), lineterm="", n=0)][2:]
            if lines:
                print(f"#### {name}")
                print("\n".join(l[:230] for l in lines if not l.startswith("@@")))


if __name__ == "__main__":
    main()
