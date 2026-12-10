"""The text of a GitHub release, from the version's own section of HISTORIAL.md (its "Reglamento").

    py -3 tools/release_notes.py v1.0.1 [out.md]

Takes the section "## 1.0.1 — ..." up to the next "## ", its "### " headings made "## ", with the install line first.
Fails when HISTORIAL.md has no section for that version: a release is not published without its notes.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def notes(version):
    version = version.lstrip("v")
    text = (ROOT / "HISTORIAL.md").read_text(encoding="utf-8")
    m = re.search(rf"^## {re.escape(version)}(?=[ \n]).*?\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    if not m:
        sys.exit(f"HISTORIAL.md has no section '## {version}': write it before the release")
    body = re.sub(r"^### ", "## ", m.group(1).strip(), flags=re.M)
    install = (f"**Instalación:** extraer `SA-Together-v{version}.zip` en la carpeta raíz de GTA San Andreas 1.0 US; "
               "para actualizar, sobre la versión anterior.")
    return f"{install}\n\n{body}\n"


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = notes(sys.argv[1])
    if len(sys.argv) > 2:
        pathlib.Path(sys.argv[2]).write_text(out, encoding="utf-8", newline="\n")
    else:
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stdout.write(out)
