"""Builds and runs the 2.1.0 tests: tools/tests/freeroam_tests.cpp (the Freeroam mode's rules, coop.ini's keys and the
old vehicle_spawner), eight_players_tests.cpp (eight players' messages, the public list, ownership) and the load test:
coop-server started here on a port of its own, with up to eight simulated clients (load_client.cpp) in two rounds,
its memory read before, between and after them. Needs the release build (py -3 tools/build.py dist, or client and
server). Its files go to build/freeroam-tests.

    py -3 tools/tests/run_freeroam_tests.py [--seconds 20] [--port 17790] [--no-load]
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CXX = ROOT / "toolchain" / "llvm-mingw" / "bin" / "i686-w64-mingw32-clang++.exe"
OBJ = ROOT / "build" / "release" / "obj"
SERVER = ROOT / "build" / "release" / "bin" / "coop-server.exe"
WORK = ROOT / "build" / "freeroam-tests"
ZT = ROOT / "third_party" / "zerotier"
FLAGS = ["-std=c++20", "-O1", "-m32", "-march=i686", "-mfpmath=sse", "-msse2", "-static", "-Wall", "-Wextra", "-Werror",
         "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", f"-I{ROOT / 'src'}", f"-I{ROOT / 'src' / 'client'}",
         f"-I{ROOT / 'third_party' / 'enet' / 'include'}", f"-I{ZT}", f"-I{ZT / 'include'}"]
LIBS = ["-lcrypt32", "-lws2_32", "-lwinmm", "-lwinhttp", "-lbcrypt", "-liphlpapi", "-lshell32", "-lole32", "-loleaut32", "-luuid"]


def build(name):
    objs = [str(p) for d in ("common", "zerotier", "enet") for p in sorted((OBJ / d).glob("*.o"))]
    if not objs:
        sys.exit("No objects: build first (py -3 tools/build.py dist)")
    exe = WORK / f"{name}.exe"
    r = subprocess.run([str(CXX), *FLAGS, str(Path(__file__).with_name(f"{name}.cpp")), *objs, "-o", str(exe), *LIBS],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout + r.stderr)
    return exe


def run(exe, *args, timeout=600):
    print(f"--- {exe.name} {' '.join(args)}", flush=True)
    r = subprocess.run([str(exe), *args], cwd=WORK, timeout=timeout, capture_output=True, text=True, encoding="utf-8", errors="replace")
    sys.stdout.write(r.stdout + r.stderr)
    return r.returncode


def sources():
    """What the code must still say: the spawner's place taken by the Freeroam mode, the menu shut while it is off."""
    text = lambda p: (ROOT / p).read_text(encoding="utf-8")
    checks = [
        ("src/client/entities/personal-car/PersonalCars.cpp", r"bool SpawnerAllowed\(\) \{ return Net\(\)\.Online\(\) && Net\(\)\.Freeroam\(\); \}"),
        ("src/client/widgets/mod-menu/ModMenu.cpp", r"fm::MenuAccess\(g\)"),
        ("src/client/widgets/mod-menu/ModMenu.cpp", r"if \(Refused\(Access\(\)\)\) return"),
        ("src/client/features/cheats/Cheats.cpp", r"from != Net\(\)\.HostId\(\) && Net\(\)\.Freeroam\(\)"),
        ("src/client/features/time-weather/World.h", r"host, Freeroam mode"),
        ("src/server/app/server/Server.cpp", r"case C_FREEROAM"),
        ("src/launcher/pages/host/HostPage.cpp", r'"connect", "freeroam"'),
        ("src/launcher/pages/settings/SettingsPage.cpp", r'\{"keys", "mod_menu", VK_F6\}'),
        ("src/launcher/pages/settings/SettingsPage.cpp", r"\{\"keys\", \"ramp\", 'J'\}"),
    ]
    bad = 0
    for path, pattern in checks:
        if not re.search(pattern, text(path)):
            print(f"FAIL {path}: no {pattern}")
            bad += 1
    old = [p for p in (ROOT / "src").rglob("*.*") if p.suffix in (".cpp", ".h") and re.search(r"vehicleSpawner|VEHICLE_SPAWNER", p.read_text(encoding="utf-8", errors="replace"))]
    for p in old:
        print(f"FAIL {p.relative_to(ROOT)}: still names the old spawner")
    bad += len(old)
    print(f"sources: {len(checks) + 1 - bad} of {len(checks) + 1} as they must be")
    return bad


class PMC(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD)] + [(n, ctypes.c_size_t) for n in (
        "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage",
        "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage", "PrivateUsage")]


def private_kb(pid):
    k32, psapi = ctypes.windll.kernel32, ctypes.windll.psapi
    h = k32.OpenProcess(0x1000 | 0x0010, False, pid)
    pmc = PMC()
    pmc.cb = ctypes.sizeof(PMC)
    ok = psapi.GetProcessMemoryInfo(h, ctypes.byref(pmc), pmc.cb)
    k32.CloseHandle(h)
    return pmc.PrivateUsage // 1024 if ok else -1


def stop(pid):
    k32 = ctypes.windll.kernel32
    h = k32.OpenEventW(0x0002, False, f"Local\\SA-Together-stop-{pid}")
    if h:
        k32.SetEvent(h)
        k32.CloseHandle(h)
    return bool(h)


def load(client, port, seconds):
    if not SERVER.exists():
        print(f"FAIL no {SERVER}")
        return 1
    data = WORK / "server-data"
    data.mkdir(exist_ok=True)
    ini = WORK / "server.ini"
    ini.write_text("[server]\r\nname = Load test\r\nport = %d\r\nmax_players = 8\r\ninternet = 0\r\nturn = off\r\nfreeroam = 1\r\n" % port,
                   encoding="utf-8")
    token = "loadtest-token"
    log = open(WORK / "server-console.txt", "w", encoding="utf-8", errors="replace")
    srv = subprocess.Popen([str(SERVER), "--config", str(ini), "--data", str(data), "--port", str(port), "--max", "8", "--freeroam", "1",
                            "--host-token", token], cwd=WORK, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
    failed = 0
    try:
        time.sleep(2.0)
        if srv.poll() is not None:
            print("FAIL the server stopped at once")
            return 1
        base = private_kb(srv.pid)
        failed += run(client, "--port", str(port), "--clients", "8", "--seconds", str(seconds), "--host-token", token, "--refusals") != 0
        time.sleep(1.5)
        first = private_kb(srv.pid)
        failed += run(client, "--port", str(port), "--clients", "8", "--seconds", str(max(5, seconds // 2)), "--host-token", token) != 0
        time.sleep(1.5)
        second = private_kb(srv.pid)
        for n in (2, 5):  # fewer players than the room has: the same relay
            failed += run(client, "--port", str(port), "--clients", str(n), "--seconds", "4", "--host-token", token) != 0
        time.sleep(1.5)
        third = private_kb(srv.pid)
        grew = third - first
        print(f"server memory (private): {base} KB at the start, {first} KB after the first round, {second} KB after the second, "
              f"{third} KB after two more: {grew:+d} KB since the first")
        if grew > 2048:
            print("FAIL the server's memory keeps growing")
            failed += 1
    finally:
        stopped = stop(srv.pid)
        try:
            code = srv.wait(timeout=10)
        except subprocess.TimeoutExpired:
            srv.kill()
            code = "killed"
        log.close()
    text = (data / "server.log").read_text(encoding="utf-8", errors="replace") if (data / "server.log").exists() else ""
    kicked = len(re.findall(r"too much data|kicked|was kicked", text))
    joined = len(re.findall(r" joined as player ", text))
    errors = [l for l in text.splitlines() if "] ERR " in l]
    warnings = [l for l in text.splitlines() if "] WRN " in l]
    print(f"server: stopped by its event {'yes' if stopped else 'no'}, exit {code}; {joined} joins in its log, {kicked} kicks, {len(errors)} errors, {len(warnings)} warnings")
    for l in (errors + warnings)[:8]:
        print("  " + l)
    if not stopped or code not in (0,) or kicked or errors:
        failed += 1
    return failed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=int, default=20)
    ap.add_argument("--port", type=int, default=17790)
    ap.add_argument("--no-load", action="store_true")
    a = ap.parse_args()
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    failed = sources()
    failed += run(build("freeroam_tests"), str(WORK)) != 0
    failed += run(build("eight_players_tests")) != 0
    if not a.no_load:
        failed += load(build("load_client"), a.port, a.seconds)
    print("ALL TESTS OK" if not failed else f"{failed} FAILED")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
