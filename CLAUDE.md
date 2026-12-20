# SA:Together

Fork de SA:COOP para GTA San Andreas 1.0 US. C++20, x86 de 32 bits. Responder en español.

## Compilar

```
py -3 tools/build.py client   2>&1 | grep -E "error|warning|BUILD"
py -3 tools/build.py server   2>&1 | grep -E "error|warning|BUILD"
py -3 tools/build.py launcher 2>&1 | grep -E "error|warning|BUILD"
py -3 tools/build.py dist     2>&1 | grep -E "error|warning|BUILD"   # todo + dist/SA-Together.zip
```

- Compilador: `toolchain/llvm-mingw`. Salida: `build/release/bin`. Release `-O2` por defecto; `--debug` usa `-O0`.
- Compilar un objetivo a la vez: comparten los objetos de `common`.
- No usar `msbuild`, CMake, Visual Studio ni `--clean`.
- `sa_together.exe` abierto bloquea su propio enlace (`Permission denied`), también en `dist`. No cerrarlo: pedir que lo cierren.

## Comprobar

- `py -3 tools/fsd_check.py`: capas de `src/`.
- `py -3 tools/i18n_check.py` y `py -3 tools/spanish_check.py`: textos en inglés y español (con `PYTHONIOENCODING=utf-8`).

## Git

- Commits en español y sin coautor.
- No hacer `push`, etiquetas ni releases sin permiso.
- Cambios y versiones: `HISTORIAL.md`.
