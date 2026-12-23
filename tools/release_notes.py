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
    tag = version
    pre = version.startswith("pre")  # a pre-release for testing (pre2.1.0, pre2.1.0-2): the notes of 2.1.0
    version = re.sub(r"-\d+$", "", version[3:] if pre else version.lstrip("v"))
    text = (ROOT / "HISTORIAL.md").read_text(encoding="utf-8")
    m = re.search(rf"^## {re.escape(version)}(?=[ \n]).*?\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    if not m:
        sys.exit(f"HISTORIAL.md has no section '## {version}': write it before the release")
    body = re.sub(r"^### ", "## ", m.group(1).strip(), flags=re.M)
    if pre:
        n = re.search(r"-(\d+)$", tag)
        body = (f"**Versión de prueba de la {version}, no es una versión publicada:** el lanzador la lista con la etiqueta «pre» "
                f"pero no la instala (sin firma): descargar el zip e instalar a mano. "
                f"Su juego dice `{version}-pre{n.group(1) if n else ''}`. Se borra al publicar la definitiva.\n\n") + body
    install = ("**Instalación:** descargar `sa_together.exe` y abrirlo: instala SA:Together en GTA San Andreas 1.0 US "
               "(o lo actualiza desde su pestaña Versiones). A mano: extraer "
               f"`SA-Together-{tag if pre else 'v' + version}.zip` en la carpeta raíz del juego; para actualizar, sobre la versión anterior.")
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
