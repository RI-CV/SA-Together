#!/usr/bin/env python3
"""
Checks the launcher's texts (python tools/launcher_texts.py, exit code 1 when something is wrong): every English text of a
TR("Russian", "English") has its Spanish one in src/launcher/shared/lib/i18n/Spanish.cpp, none is there twice or for nothing,
a piece put around a name keeps its spaces, and no text uses a letter the launcher's fonts lack (with fontTools installed).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LAUNCHER = ROOT / "src" / "launcher"
TABLE = LAUNCHER / "shared" / "lib" / "i18n" / "Spanish.cpp"
ONE = r'L"(?:[^"\\\n]|\\.)*"'
TEXT = rf"{ONE}(?:\s*{ONE})*"


def plain(literal):
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', literal))


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    errors, used = [], {}
    for f in sorted(LAUNCHER.rglob("*")):
        if f.suffix not in (".cpp", ".h") or f.name in ("Lang.h", "Spanish.cpp"):
            continue
        code = re.sub(r"(?m)^\s*//.*$", "", f.read_text(encoding="utf-8"))
        calls = list(re.finditer(rf"\bTR\(\s*({TEXT})\s*,\s*({TEXT})\s*\)", code))
        if len(calls) != len(re.findall(r"\bTR\(", code)):
            errors.append(f"{f.name}: a TR whose texts are not plain literals")
        for c in calls:
            used.setdefault(plain(c[2]), f.name)
    pairs = [(plain(a), plain(b)) for a, b in re.findall(rf"\{{({TEXT}),\s*({TEXT})\}}", TABLE.read_text(encoding="utf-8"))]
    have = dict(pairs)
    errors += [f"{where}: no Spanish text: {en}" for en, where in used.items() if en not in have]
    errors += [f"nobody says: {en}" for en in have if en not in used]
    if len(have) != len(pairs):
        errors.append("twice: " + ", ".join(sorted({en for en, _ in pairs if sum(e == en for e, _ in pairs) > 1})))
    for en, es in pairs:
        if not es or re.search("[А-Яа-яЁё]", es):
            errors.append(f"not Spanish: {en} -> {es}")
        # «Version » and the like: the space parts the piece from what comes after or before it
        if en[:1].isspace() != es[:1].isspace() or en[-1:].isspace() != es[-1:].isspace():
            errors.append(f"other spaces at the ends: [{en}] -> [{es}]")
    try:
        from fontTools.ttLib import TTFont
    except ImportError:
        print("fontTools is not installed: the letters of the fonts were not checked")
    else:
        for font in sorted((LAUNCHER / "res" / "fonts").glob("*.ttf")):
            known = TTFont(font).getBestCmap()
            small = font.stem == "sa-text"  # the lines of text: the only face with the sign · of the folders' list
            lack = {c for _, es in pairs for c in es + es.upper() if ord(c) not in known and (small or c != "·")}
            if lack:
                errors.append(f"{font.name} lacks: {''.join(sorted(lack))}")
    print("\n".join(errors) if errors else f"Launcher texts: ok ({len(pairs)})")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
