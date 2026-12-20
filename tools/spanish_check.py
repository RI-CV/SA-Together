#!/usr/bin/env python3
"""
Checks that every English text of the interface has its Spanish one (python tools/spanish_check.py, exit code 1 when one
is missing).

The texts are in the code as TR("Russian", "English"); the Spanish ones are in src/client/shared/config/Spanish.cpp, by
their English text. Both must have the same printf parts in the same order. The server's texts (src/server) are
translated by the client that shows them: theirs go into the same file, to its second table.

  --list     the English texts without a Spanish one, with their places
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLIENT = ROOT / "src" / "client"
TABLE = CLIENT / "shared" / "config" / "Spanish.cpp"
STRING = r'"(?:[^"\\\n]|\\.)*"'
TOKEN = re.compile(r"//[^\n]*|/\*.*?\*/|" + STRING + r"|'(?:[^'\\\n]|\\.)+'|\bTR\(|\d[\w'.]*|\w+|\S", re.S)
FORMAT = re.compile(r"%(?:%|[-+ #0]*\d*(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z)?[a-zA-Z])")
RUSSIAN = re.compile("[А-Яа-яЁё]")


def tokens(text):
    return [(m.start(), m.group()) for m in TOKEN.finditer(text) if not m.group().startswith(("//", "/*"))]


def texts():
    """{English: [(file, line, Russian)]} of every TR, and the places whose English is not a plain literal."""
    found, odd = {}, []
    for f in sorted(CLIENT.rglob("*")):
        if f.suffix not in (".cpp", ".h") or f == TABLE:
            continue
        text = f.read_text(encoding="utf-8")
        toks = tokens(text)
        for i, (pos, tok) in enumerate(toks):
            if tok != "TR(":
                continue
            depth, args, j = 1, [[]], i + 1
            while j < len(toks):
                t = toks[j][1]
                depth += t in ("TR(", "(", "[", "{")
                depth -= t in (")", "]", "}")
                if not depth:
                    break
                if t == "," and depth == 1:
                    args.append([])
                else:
                    args[-1].append(t)
                j += 1
            line = text.count("\n", 0, pos) + 1
            en = [t for t in args[1] if t != "L"] if len(args) == 2 else []
            if en and all(t[0] == '"' for t in en):
                ru = "".join(t[1:-1] for t in args[0] if t[0] == '"')
                found.setdefault("".join(t[1:-1] for t in en), []).append((f.relative_to(CLIENT).as_posix(), line, ru))
            else:
                odd.append((f.relative_to(CLIENT).as_posix(), line, " ".join(t for a in args for t in a)))
    return found, odd


def table():
    """[(English, Spanish)] of Spanish.cpp, both tables."""
    toks = [t for _, t in tokens(TABLE.read_text(encoding="utf-8"))] if TABLE.exists() else []
    pairs, i = [], 0
    while i < len(toks):
        if toks[i] == "{" and i + 1 < len(toks) and toks[i + 1][0] == '"':
            sides, i = [""], i + 1
            while toks[i] != "}":
                if toks[i] == ",":
                    sides.append("")
                elif toks[i][0] == '"':
                    sides[-1] += toks[i][1:-1]
                i += 1
            pairs.append(tuple(sides[:2]))
        i += 1
    return pairs


if __name__ == "__main__":
    found, odd = texts()
    pairs = table()
    have = dict(pairs)
    errors = []
    for en, places in found.items():
        if en not in have:
            errors.append(f"{places[0][0]}:{places[0][1]}: no Spanish text: {en}")
    if "--list" in sys.argv:
        print("\n".join(errors))
        print(f"{len(found)} texts, {len(errors)} without Spanish")
        for o in odd:
            print("not a literal:", *o)
        for en, places in found.items():
            if len({p[2] for p in places}) > 1:
                print("one English, several Russian:", repr(en), places)
        sys.exit()
    for en, es in pairs:
        if FORMAT.findall(en) != FORMAT.findall(es):
            errors.append(f"Spanish.cpp: other printf parts: {en} -> {es}")
        if RUSSIAN.search(es) or not es:
            errors.append(f"Spanish.cpp: not Spanish: {en} -> {es}")
    if len(have) != len(pairs):
        seen = set()
        errors += [f"Spanish.cpp: twice: {en}" for en, _ in pairs if en in seen or seen.add(en)]
    server = "".join(f.read_text(encoding="utf-8") for f in sorted((ROOT / "src" / "server").rglob("*.cpp")))
    server = re.sub(r'"\s*\n\s*"', "", server)
    errors += [f"Spanish.cpp: neither the client nor the server says: {en}" for en, _ in pairs if en not in found and f'"{en}"' not in server]
    print("\n".join(errors) if errors else f"Spanish check: ok ({len(pairs)} texts)")
    sys.exit(1 if errors else 0)
