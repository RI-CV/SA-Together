"""Signs a release of SA:Together: the launcher installs only files its signed list names (src/common/lib/release-sign).

    py -3 tools/sign_release.py --new-key                 a new key, once: prints the public half to put in ReleaseSign.h
    py -3 tools/sign_release.py --public                  the public half of the key there is
    py -3 tools/sign_release.py v2.0.3                     downloads the release's zip (gh), signs it and uploads the .sig
    py -3 tools/sign_release.py v2.0.3 --zip dist/SA-Together.zip --no-upload    signs a local zip, writes the .sig beside it

The private key lives outside the repository: %USERPROFILE%\\SA-Together-firma\\release-signing.key, or the file
SATOGETHER_SIGNING_KEY names. Never commit it, send it or put it in a CI secret: whoever has it can make every launcher
install anything. Keep a copy on a USB stick or in a password manager; a lost key means a new one and a launcher that
asks for the full download by hand once.

The signature is Ed25519 as ZeroTier's core makes it (common/lib/crypto: crypto::Sign): RFC 8032 over the first 32 bytes
of the message's SHA-512. Pure Python, no packages.
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

REPO = "RI-CV/SA-Together"
ROOT = Path(__file__).resolve().parent.parent

# --- Ed25519 (RFC 8032) -------------------------------------------------------------------------------------------------
P = 2**255 - 19
L = 2**252 + 27742317777372353535851937790883648493
D = -121665 * pow(121666, P - 2, P) % P
I = pow(2, (P - 1) // 4, P)


def _xrecover(y):
    xx = (y * y - 1) * pow(D * y * y + 1, P - 2, P)
    x = pow(xx, (P + 3) // 8, P)
    if (x * x - xx) % P:
        x = x * I % P
    return P - x if x % 2 else x


_BY = 4 * pow(5, P - 2, P) % P
_B = (_xrecover(_BY), _BY, 1, _xrecover(_BY) * _BY % P)


def _add(a, b):
    x1, y1, z1, t1 = a
    x2, y2, z2, t2 = b
    aa = (y1 - x1) * (y2 - x2) % P
    bb = (y1 + x1) * (y2 + x2) % P
    c = t1 * 2 * D * t2 % P
    dd = z1 * 2 * z2 % P
    e, f, g, h = bb - aa, dd - c, dd + c, bb + aa
    return (e * f % P, g * h % P, f * g % P, e * h % P)


def _mul(s, p):
    q = (0, 1, 1, 0)
    while s:
        if s & 1:
            q = _add(q, p)
        p = _add(p, p)
        s >>= 1
    return q


def _encode(p):
    x, y, z, _ = p
    zi = pow(z, P - 2, P)
    x, y = x * zi % P, y * zi % P
    return (y | (x & 1) << 255).to_bytes(32, "little")


def _expand(seed):
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def public_key(seed: bytes) -> bytes:
    a, _ = _expand(seed)
    return _encode(_mul(a, _B))


def ed25519_sign(seed: bytes, msg: bytes) -> bytes:
    a, prefix = _expand(seed)
    pub = _encode(_mul(a, _B))
    r = int.from_bytes(hashlib.sha512(prefix + msg).digest(), "little") % L
    big_r = _encode(_mul(r, _B))
    k = int.from_bytes(hashlib.sha512(big_r + pub + msg).digest(), "little") % L
    return big_r + ((r + k * a) % L).to_bytes(32, "little")


def ed25519_verify(pub: bytes, msg: bytes, sig: bytes) -> bool:
    """For the self-check after signing: decodes the point and compares [S]B with R + [k]A."""
    y = int.from_bytes(pub, "little") & ((1 << 255) - 1)
    x = _xrecover(y)
    if x & 1 != pub[31] >> 7:
        x = P - x
    a_pt = (x, y, 1, x * y % P)
    s = int.from_bytes(sig[32:], "little")
    if s >= L:
        return False
    k = int.from_bytes(hashlib.sha512(sig[:32] + pub + msg).digest(), "little") % L
    return _encode(_mul(s, _B)) == _encode(_add(_mul(k, a_pt), _point(sig[:32])))


def _point(b):
    y = int.from_bytes(b, "little") & ((1 << 255) - 1)
    x = _xrecover(y)
    if x & 1 != b[31] >> 7:
        x = P - x
    return (x, y, 1, x * y % P)


def zt_sign(seed: bytes, data: bytes) -> bytes:
    """crypto::Sign: ZeroTier signs the first half of the SHA-512 of the message"""
    return ed25519_sign(seed, hashlib.sha512(data).digest()[:32])


def zt_verify(pub: bytes, data: bytes, sig: bytes) -> bool:
    return ed25519_verify(pub, hashlib.sha512(data).digest()[:32], sig)


# --- the key ------------------------------------------------------------------------------------------------------------
def key_path() -> Path:
    env = os.environ.get("SATOGETHER_SIGNING_KEY")
    if env:
        return Path(env)
    return Path(os.environ.get("USERPROFILE", str(Path.home()))) / "SA-Together-firma" / "release-signing.key"


def inside_repo(path: Path) -> bool:
    try:
        path.resolve().relative_to(ROOT)
        return True
    except ValueError:
        return False


def load_seed() -> bytes:
    path = key_path()
    if inside_repo(path):
        sys.exit(f"The key must not be inside the repository: {path}")
    if not path.exists():
        sys.exit(f"No signing key at {path}. Make one with --new-key (once) or point SATOGETHER_SIGNING_KEY at it.")
    text = path.read_text(encoding="ascii").strip()
    m = re.fullmatch(r"(?:ed25519-seed )?([0-9a-f]{64})", text)
    if not m:
        sys.exit(f"{path} is not a signing key")
    return bytes.fromhex(m.group(1))


def embedded_public() -> str:
    text = (ROOT / "src" / "common" / "lib" / "release-sign" / "ReleaseSign.h").read_text(encoding="utf-8")
    return re.search(r'kPublicKey = "([^"]*)"', text).group(1)


def new_key():
    path = key_path()
    if inside_repo(path):
        sys.exit(f"The key must not be inside the repository: {path}")
    if path.exists():
        sys.exit(f"There is a key already at {path}: a new one would make every installed launcher refuse the next update.")
    path.parent.mkdir(parents=True, exist_ok=True)
    seed = os.urandom(32)
    path.write_text("ed25519-seed " + seed.hex() + "\n", encoding="ascii")
    print(f"Private key written to {path} (keep a copy somewhere safe, never in the repository).")
    print("Public key, for kPublicKey in src/common/lib/release-sign/ReleaseSign.h:")
    print(public_key(seed).hex())


# --- the list -----------------------------------------------------------------------------------------------------------
def manifest(zip_path: Path, version: str) -> bytes:
    lines = ["SA-Together-release 1", f"version {version}"]
    with zipfile.ZipFile(zip_path) as z:
        for info in sorted(z.infolist(), key=lambda i: i.filename):
            if info.is_dir():
                continue
            name = info.filename
            if "\n" in name or "\r" in name or name.startswith("/") or ".." in name.split("/"):
                sys.exit(f"An odd name in the archive: {name!r}")
            data = z.read(info)
            lines.append(f"file {hashlib.sha256(data).hexdigest()} {len(data)} {name}")
    return ("\n".join(lines) + "\n").encode("utf-8")


def sign_zip(zip_path: Path, tag: str, out: Path):
    version = tag.lstrip("v")
    if not re.fullmatch(r"[0-9.]+", version):
        sys.exit(f"Not a version tag: {tag}")
    seed = load_seed()
    pub = public_key(seed).hex()
    if embedded_public() != pub:
        sys.exit("The key here is not the one the launcher holds (kPublicKey in ReleaseSign.h): nothing signed.")
    body = manifest(zip_path, version)
    sig = zt_sign(seed, body)
    if not zt_verify(bytes.fromhex(pub), body, sig):
        sys.exit("The signature does not check out: nothing written.")
    out.write_bytes(body + b"signature " + sig.hex().encode("ascii") + b"\n")
    count = body.count(b"\nfile ")
    print(f"Signed {count} files of {zip_path.name} for {version}: {out}")


def gh(*args):
    r = subprocess.run(["gh", *args, "-R", REPO], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"gh {' '.join(args)}: {r.stderr.strip()}")
    return r.stdout


def main():
    ap = argparse.ArgumentParser(description="Signs a release of SA:Together.")
    ap.add_argument("tag", nargs="?", help="the release's tag, e.g. v2.0.3")
    ap.add_argument("--new-key", action="store_true", help="make the signing key (once)")
    ap.add_argument("--public", action="store_true", help="print the public key")
    ap.add_argument("--zip", type=Path, help="sign this zip instead of the release's")
    ap.add_argument("--no-upload", action="store_true", help="only write the .sig")
    a = ap.parse_args()
    if a.new_key:
        return new_key()
    if a.public:
        return print(public_key(load_seed()).hex())
    if not a.tag:
        ap.error("the release's tag is missing")
    name = f"SA-Together-{a.tag}"
    with tempfile.TemporaryDirectory() as tmp:
        zip_path = a.zip
        if not zip_path:
            gh("release", "download", a.tag, "--pattern", f"{name}.zip", "--dir", tmp)
            zip_path = Path(tmp) / f"{name}.zip"
        out = (zip_path.parent if a.no_upload else Path(tmp)) / f"{name}.sig"
        sign_zip(zip_path, a.tag, out)
        if a.no_upload:
            return
        gh("release", "upload", a.tag, str(out), "--clobber")
        print(f"Uploaded {out.name} to the release {a.tag}.")
        if gh("release", "view", a.tag, "--json", "isDraft", "--jq", ".isDraft").strip() != "true":
            return  # an older release, out already: only its signature was missing
        if input("Publish the release now (it leaves draft)? [y/N] ").strip().lower() == "y":
            gh("release", "edit", a.tag, "--draft=false")
            print("Published.")


if __name__ == "__main__":
    main()
