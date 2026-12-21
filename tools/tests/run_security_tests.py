"""Builds and runs tools/tests/security_tests.cpp against the objects of the last release build (py -3 tools/build.py client
first). Its files go to a folder of its own under build/, never to %LOCALAPPDATA%\\SA-Together.

    py -3 tools/tests/run_security_tests.py [--game "D:/GTA San Andreas"]

--game: a game folder; its models/player.img gives the .dff and .txd the model checks start from.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import sign_release  # noqa: E402  (the Python signer: its lists must check out in C++)

CXX = ROOT / "toolchain" / "llvm-mingw" / "bin" / "i686-w64-mingw32-clang++.exe"
OBJ = ROOT / "build" / "release" / "obj"
WORK = ROOT / "build" / "security-tests"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game")
    a = ap.parse_args()
    shutil.rmtree(WORK, ignore_errors=True)
    (WORK / "data").mkdir(parents=True)
    objs = [str(p) for d in ("common", "zerotier", "enet") for p in sorted((OBJ / d).glob("*.o"))]
    if not objs:
        sys.exit("No objects: build the client first (py -3 tools/build.py client)")
    exe = WORK / "security_tests.exe"
    cmd = [str(CXX), "-std=c++20", "-O1", "-m32", "-march=i686", "-mfpmath=sse", "-msse2", "-static", "-fstack-protector-strong",
           "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", f"-I{ROOT / 'src'}", f"-I{ROOT / 'third_party' / 'zerotier'}",
           f"-I{ROOT / 'third_party' / 'zerotier' / 'include'}", str(Path(__file__).with_name("security_tests.cpp")), *objs,
           "-o", str(exe), "-lcrypt32", "-lws2_32", "-lwinmm", "-lwinhttp", "-lbcrypt", "-liphlpapi", "-lshell32", "-lole32",
           "-loleaut32", "-luuid"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout + r.stderr)

    # a list signed by the Python signer with a throwaway key
    seed = os.urandom(32)
    body = ("SA-Together-release 1\nversion 9.9.9\nfile " + "c" * 64 + " 5 coop.asi\n").encode()
    sig = sign_release.zt_sign(seed, body)
    (WORK / "py.sig").write_bytes(body + b"signature " + sig.hex().encode() + b"\n")
    args = [str(exe), "--sig", str(WORK / "py.sig"), "--pub", sign_release.public_key(seed).hex()]
    if a.game:
        args += ["--game", a.game]
    env = dict(os.environ, SATOGETHER_LAUNCHER_DATA=str(WORK / "data") + "\\")
    r = subprocess.run(args, cwd=WORK, env=env, timeout=300)
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
