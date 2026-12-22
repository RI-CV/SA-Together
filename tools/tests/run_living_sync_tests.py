"""Builds and runs tools/tests/living_sync_tests.cpp: the living world's messages and rules (LivingSync.h), with no
game. Its files go to build/living-sync-tests.

    py -3 tools/tests/run_living_sync_tests.py
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CXX = ROOT / "toolchain" / "llvm-mingw" / "bin" / "i686-w64-mingw32-clang++.exe"
WORK = ROOT / "build" / "living-sync-tests"


def ids_unique():
    """Each of the new messages' numbers is used once in Protocol.h, and the protocol's version is still 68."""
    text = (ROOT / "src" / "common" / "api" / "protocol" / "Protocol.h").read_text(encoding="utf-8")
    ok = True
    for n in (196, 197):
        uses = re.findall(rf"^\s*[GSC]_\w+\s*=\s*{n}\s*,", text, re.M)
        if len(uses) != 1:
            print(f"FAILED: {n} is used {len(uses)} times in Protocol.h")
            ok = False
    ver = (ROOT / "src" / "common" / "config" / "version" / "Version.h").read_text(encoding="utf-8")
    version = re.search(r"kProtocolVersion\s*=\s*(\d+)", ver)
    if not version or version.group(1) != "68":
        print("FAILED: the protocol's version is not 68")
        ok = False
    return ok


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    exe = WORK / "living_sync_tests.exe"
    cmd = [str(CXX), "-std=c++20", "-O1", "-m32", "-Wall", "-Wextra", "-Werror", "-static", f"-I{ROOT / 'src'}",
           str(Path(__file__).with_name("living_sync_tests.cpp")), "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout + r.stderr)
    ok = ids_unique()
    r = subprocess.run([str(exe)], cwd=WORK, timeout=60)
    sys.exit(0 if ok and r.returncode == 0 else 1)


if __name__ == "__main__":
    main()
