// The security tests of 2.0.3, run by tools/tests/run_security_tests.py (which builds this against the objects of
// build/release/obj): the release's signed list, DPAPI and its migration, the friends' pass and private announcements,
// trust and the block, and fuzzing of every parser a stranger's bytes reach (the list's messages, INI files, .dff/.txd).
// Exit code 0: every check passed.
#include <windows.h>
#include <wincrypt.h>

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "common/api/lobby/Favorites.h"
#include "common/api/lobby/HostIdentity.h"
#include "common/api/lobby/Lobby.h"
#include "common/lib/crypto/Crypto.h"
#include "common/lib/ini/Ini.h"
#include "common/lib/release-sign/ReleaseSign.h"
#include "common/lib/rw-check/RwCheck.h"
#include "common/lib/secret/Secret.h"
#include "common/lib/shared-data/SharedData.h"
#include "common/lib/util/Util.h"

using namespace coop;

static int g_bad = 0, g_done = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        ++g_done;                                                        \
        if (!(x)) ++g_bad, printf("FAIL line %d: %s\n", __LINE__, #x);   \
    } while (0)

static std::mt19937 g_rng(20261221);
static std::string Hex(const uint8_t* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += Format("%02x", p[i]);
    return s;
}
static std::string Get(const std::wstring& p) {
    std::vector<uint8_t> b;
    ReadFileBytes(p, b);
    return std::string(b.begin(), b.end());
}
static void Put(const std::wstring& p, const std::string& s) { WriteFileBytes(p, s.data(), s.size()); }
static std::string Mutate(std::string s) {
    int n = 1 + g_rng() % 4;
    for (int i = 0; i < n && !s.empty(); ++i) {
        size_t at = g_rng() % s.size();
        switch (g_rng() % 5) {
            case 0: s[at] = (char)g_rng(); break;
            case 1: s[at] ^= (char)(1 << (g_rng() % 8)); break;
            case 2: s.erase(at, 1 + g_rng() % 8); break;
            case 3: s.insert(at, std::string(1 + g_rng() % 8, (char)g_rng())); break;
            case 4: s.resize(at); break;
        }
    }
    return s;
}
// A fresh process: identity::Own() keeps its first answer
static std::string Child(const char* what) {
    char cmd[128];
    sprintf(cmd, ".\\security_tests.exe %s", what);
    FILE* f = _popen(cmd, "r");
    char line[256] = {};
    if (f) fgets(line, sizeof line, f), _pclose(f);
    return Trim(line);
}

// --- 1. the release's signed list -----------------------------------------------------------------------------------
static void Release(const char* pythonSig, const char* pythonPub) {
    crypto::SignKey key = crypto::NewSignKey();
    const std::string pub = Hex(key.pub, 32);
    std::string body = "SA-Together-release 1\nversion 2.0.3\nfile " + std::string(64, 'a') + " 12 coop.asi\nfile " + std::string(64, 'b') +
                       " 3 coop/coop.ini\n";
    uint8_t sig[crypto::kSignLen];
    crypto::Sign(key, body.data(), body.size(), sig);
    std::string text = body + "signature " + Hex(sig, sizeof sig) + "\n";
    release_sign::Manifest m;
    CHECK(release_sign::Verify(text, "2.0.3", m, pub.c_str()) == release_sign::Check::Ok && m.files.size() == 2 && m.files["coop.asi"].size == 12);
    CHECK(release_sign::Verify(text, "2.0.4", m, pub.c_str()) == release_sign::Check::OtherVersion);
    CHECK(release_sign::Verify(body, "2.0.3", m, pub.c_str()) == release_sign::Check::Malformed);  // no signature
    std::string other = text;
    other[other.find("12 coop.asi")] = '9';  // another size: the signature no longer holds
    CHECK(release_sign::Verify(other, "2.0.3", m, pub.c_str()) == release_sign::Check::BadSignature);
    crypto::SignKey stranger = crypto::NewSignKey();
    CHECK(release_sign::Verify(text, "2.0.3", m, Hex(stranger.pub, 32).c_str()) == release_sign::Check::BadSignature);
    CHECK(release_sign::Verify(text, "2.0.3", m) == release_sign::Check::BadSignature);  // the real key never signed this
    int ok = 0;
    for (int i = 0; i < 3000; ++i) {
        std::string t = Mutate(text);
        if (release_sign::Verify(t, "2.0.3", m, pub.c_str()) == release_sign::Check::Ok && t != text) ++ok;
    }
    CHECK(ok == 0 || ok < 5);  // a change after the signature line (trailing bytes) is the only one that may stay valid
    // a list signed by tools/sign_release.py (pure Python Ed25519) checks out here
    if (pythonSig && pythonPub) {
        std::string py = Get(Utf8ToWide(pythonSig));
        CHECK(release_sign::Verify(py, "9.9.9", m, pythonPub) == release_sign::Check::Ok && m.files.count("coop.asi"));
        py[py.find("coop.asi") - 3] ^= 1;
        CHECK(release_sign::Verify(py, "9.9.9", m, pythonPub) == release_sign::Check::BadSignature);
    }
    CHECK(release_sign::Sha256Hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    printf("release signature: done\n");
}

// --- 2. DPAPI ---------------------------------------------------------------------------------------------------------
static std::string SealedElsewhere(const std::string& plain) {  // as another user's or PC's: our entropy does not open it
    DATA_BLOB in{(DWORD)plain.size(), (BYTE*)plain.data()}, out{};
    static char other[] = "another-program";
    DATA_BLOB e{(DWORD)strlen(other), (BYTE*)other};
    CryptProtectData(&in, L"x", &e, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    std::string s = "dpapi:" + Hex(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}

static void Dpapi() {
    std::string sealed = secret::Protect("clave de prueba ñ"), out;
    CHECK(secret::IsProtected(sealed) && sealed.find("clave") == std::string::npos);
    CHECK(secret::Reveal(sealed, out) == secret::Read::Protected && out == "clave de prueba ñ");
    CHECK(secret::Reveal("plain", out) == secret::Read::Plain && out == "plain");
    CHECK(secret::Protect("").empty() && secret::Reveal("", out) == secret::Read::Plain && out.empty());
    CHECK(secret::Reveal("dpapi:zz", out) == secret::Read::Failed && out.empty());
    CHECK(secret::Reveal("dpapi:", out) == secret::Read::Failed);
    CHECK(secret::Reveal(SealedElsewhere("x"), out) == secret::Read::Failed && out.empty());
    for (int i = 0; i < 300; ++i) secret::Reveal(Mutate(sealed), out);  // no crash, no hang

    // the identity file: plain (the first builds) -> sealed at once, the same server_id; sealed elsewhere -> set aside
    const std::wstring dir = shared_data::Folder(), file = dir + L"host_identity.ini", foreign = dir + L"host_identity.otro-pc.ini";
    DeleteFileW(file.c_str()), DeleteFileW(foreign.c_str());
    std::string id = Child("id");
    CHECK(identity::ParseServerId(id) == id && !id.empty());
    std::string text = Get(file);
    CHECK(text.find("clave_privada = dpapi:") != std::string::npos && text.find("secreto_confianza = dpapi:") != std::string::npos);
    // the same key written plain, as 2.0.3's first builds did
    crypto::SignKey k = crypto::NewSignKey();
    std::string plainFile = "[identidad]\r\nformato = 1\r\nclave_privada = " + Hex(k.priv, 32) + "\r\nclave_publica = " + Hex(k.pub, 32) + "\r\n";
    Put(file, plainFile);
    std::string migrated = Child("id");
    CHECK(migrated == identity::ServerIdOf(k.pub));
    text = Get(file);
    CHECK(text.find(Hex(k.priv, 32)) == std::string::npos && text.find("clave_privada = dpapi:") != std::string::npos);
    CHECK(Child("id") == migrated);  // read back sealed
    // copied from another PC: a new identity, the old file aside, nothing hangs
    std::string copied = text;
    size_t at = copied.find("clave_privada = ") + 16, end = copied.find("\r\n", at);
    copied.replace(at, end - at, SealedElsewhere(Hex(k.priv, 32)));
    Put(file, copied);
    DWORD t0 = GetTickCount();
    std::string fresh = Child("id");
    CHECK(!fresh.empty() && fresh != migrated && Get(foreign) == copied && GetTickCount() - t0 < 10000);
    printf("DPAPI: done\n");
}

// --- 3. the friends' pass, private announcements, asks, trust and the block ---------------------------------------------
static identity::Key NewKey() {
    identity::Key k;
    k.key = crypto::NewSignKey();
    k.serverId = identity::ServerIdOf(k.key.pub);
    crypto::Random(k.trust, sizeof k.trust);
    return k;
}

static void Friends() {
    identity::Key host = NewKey(), other = NewKey();
    std::string pass = identity::PassOf(host, "Rafa_CJ");
    identity::Pass p;
    CHECK(identity::ParsePass(pass, p) && p.serverId == host.serverId && p.host == "Rafa_CJ" && !memcmp(p.trust, host.trust, 16));
    CHECK(!identity::ParsePass(pass.substr(0, pass.size() - 9), p) || p.host != "Rafa_CJ");
    CHECK(!identity::ParsePass("SATPASE1 SAT-0000-0000-0000-0000 00", p));
    for (int i = 0; i < 2000; ++i) identity::ParsePass(Mutate(pass), p);

    // a private game: the friend opens it with the pass, and sees the host's server_id proven
    lobby::Session s = lobby::NewSession();
    s.game.host = "Rafa_CJ", s.game.version = "2.0.3/68", s.game.language = "es";
    std::string inner = lobby::Announce(s.game) + "\n" + lobby::AnnounceHostId(host, s.game.id, "Rafa_CJ");
    std::string sealed = lobby::SealPrivate(host.trust, inner), opened;
    CHECK(sealed.size() < 4096 && lobby::OpenPrivate(host.trust, sealed, opened) && opened == inner);
    CHECK(!lobby::OpenPrivate(other.trust, sealed, opened));
    lobby::Friend fr{host.serverId}, wrong{host.serverId};
    memcpy(fr.trust, host.trust, 16), memcpy(wrong.trust, other.trust, 16);
    auto list = lobby::Collect({}, {}, {sealed}, {fr});
    CHECK(list.size() == 1 && list[0].privateGame && list[0].ServerId() == host.serverId && list[0].host == "Rafa_CJ");
    CHECK(lobby::Collect({}, {}, {sealed}, {wrong}).empty());  // a pass from before the new trust key opens nothing
    // somebody with the pass cannot speak for the host: the HOSTID inside must be the friend's own
    std::string forged = lobby::SealPrivate(host.trust, lobby::Announce(s.game) + "\n" + lobby::AnnounceHostId(other, s.game.id, "Rafa_CJ"));
    CHECK(lobby::Collect({}, {}, {forged}, {fr}).empty());
    // its end, sealed the same way
    std::string gone = lobby::SealPrivate(host.trust, lobby::Gone(s));
    CHECK(lobby::Collect({}, {}, {sealed, gone}, {fr}).empty());
    // a private game is not in the public rows
    CHECK(favorites::PublicRows(list, favorites::Filter{L"", "", false}).empty());
    for (int i = 0; i < 2000; ++i) lobby::Collect({Mutate(lobby::Announce(s.game))}, {}, {Mutate(sealed)}, {fr});

    // a signed request: the host learns the asker's server_id; for another game or a broken signature, nothing
    lobby::Ask a;
    a.nickname = "Friend", a.reply = "0123456789abcdef01234567", a.serverId = host.serverId;
    crypto::Random(a.pub, sizeof a.pub);
    lobby::SignAsk(a, other, s.game.id);
    std::string text = lobby::FormatAsk(a);
    lobby::Ask got;
    CHECK(lobby::ParseAsk(text, got, s.game.id) && got.askerId == other.serverId && got.wantsProof);
    CHECK(lobby::ParseAsk(text, got, "ffffffffffffffff") && got.askerId.empty());
    std::string broken = text;
    broken[broken.size() - 3] = broken[broken.size() - 3] == '0' ? '1' : '0';
    CHECK(lobby::ParseAsk(broken, got, s.game.id) && got.askerId.empty());
    lobby::Ask old = a;
    old.signedByAsker = false;
    CHECK(lobby::ParseAsk(lobby::FormatAsk(old), got, s.game.id) && got.askerId.empty() && got.wantsProof);  // b83477c's form
    old.serverId.clear();
    CHECK(lobby::ParseAsk(lobby::FormatAsk(old), got, s.game.id) && !got.wantsProof);  // 2.0.2's form
    for (int i = 0; i < 3000; ++i) lobby::ParseAsk(Mutate(text), got, s.game.id);

    // trust and the block, by server_id, in the shared folder's files
    const std::wstring dir = shared_data::Folder();
    DeleteFileW((dir + L"favorites.ini").c_str()), DeleteFileW((dir + L"bloqueados.ini").c_str());
    CHECK(identity::ParsePass(pass, p) && favorites::AddPass(p));
    Sleep(1100);  // List reads the file again a second later
    CHECK(favorites::Trusted(host.serverId) && favorites::Friends().size() == 1);
    CHECK(Get(dir + L"favorites.ini").find(Hex(host.trust, 16)) == std::string::npos);  // the pass is sealed
    CHECK(favorites::SetTrusted(host.serverId, "", false));
    Sleep(1100);
    CHECK(!favorites::Trusted(host.serverId) && favorites::Friends().size() == 1);  // still a friend whose games show
    CHECK(favorites::Block(host.serverId, "Rafa_CJ"));
    Sleep(1100);
    CHECK(favorites::Blocked(host.serverId) && favorites::List().empty() && favorites::Friends().empty());
    CHECK(!favorites::SetTrusted(host.serverId, "", true));  // a blocked one is not trusted
    CHECK(favorites::Unblock(host.serverId));
    Sleep(1100);
    CHECK(!favorites::Blocked(host.serverId));

    // our own pass: kept trusted, no sealed copy; Friends() takes the trust secret of now, also after a new one
    identity::Pass mine;
    CHECK(identity::ParsePass(identity::PassOf(identity::Own(), "Yo_Mismo"), mine) && favorites::AddPass(mine));
    Sleep(1100);
    auto ownFriend = [](lobby::Friend& out) {
        for (const lobby::Friend& f : favorites::Friends())
            if (f.serverId == identity::Own().serverId) return out = f, true;
        return false;
    };
    lobby::Friend me;
    CHECK(favorites::Trusted(identity::Own().serverId) && ownFriend(me) && !memcmp(me.trust, identity::Own().trust, 16));
    CHECK(identity::RegenerateTrust());
    Sleep(2100);  // Own() reads the file again
    CHECK(ownFriend(me) && !memcmp(me.trust, identity::Own().trust, 16));
    CHECK(!favorites::Block(identity::Own().serverId, "Yo_Mismo"));  // nobody blocks himself
    printf("friends, private games, trust and block: done\n");
}

// --- 4. the public list's parsers -----------------------------------------------------------------------------------
static void ListFuzz() {
    lobby::Session s = lobby::NewSession();
    s.game.host = "Host", s.game.mission = "Misión", s.game.version = "2.0.3/68", s.game.language = "es";
    identity::Key k = NewKey();
    const std::string seeds[] = {lobby::Announce(s.game), lobby::Gone(s), lobby::AnnounceHostId(k, s.game.id, "Host"), lobby::Link(s.game),
                                 "ANSWER " + std::string(200, 'a')};
    lobby::Game g;
    lobby::End e;
    std::string id;
    lobby::HostId h;
    int n = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string t = Mutate(seeds[i % 5]);
        n += lobby::Parse(t, g, e);
        lobby::ParseHostId(t, id, h);
        lobby::ParseLink(t, g);
        identity::ParseServerId(t);
        std::string sid, host;
        identity::ParseShared(t, sid, host);
    }
    CHECK(n < 20000);
    std::vector<std::string> games, ids;
    for (int i = 0; i < 400; ++i) games.push_back(Mutate(seeds[0])), ids.push_back(Mutate(seeds[2]));
    lobby::Collect(games, ids);
    CHECK(true);
    printf("list parsers fuzzed: done\n");
}

// --- 5. INI files ---------------------------------------------------------------------------------------------------
static void IniFuzz() {
    const std::wstring path = shared_data::Folder() + L"fuzz.ini";
    std::string seed = "; comment\r\n[connect]\r\npassword = dpapi:00ff\r\nhost = 1.2.3.4\r\n[favorito_1]\r\napodo_host = A\r\nserver_id = x\r\n";
    for (int i = 0; i < 2000; ++i) {
        Put(path, Mutate(seed));
        Ini ini;
        if (ini.Load(path)) {
            ini.Get("connect", "password");
            ini.Keys("favorito_1");
            ini.Set("x", "y", "z");
            ini.RemoveKey("connect", "host");
            ini.Save(path);
        }
    }
    DeleteFileW(path.c_str());
    CHECK(true);
    printf("INI fuzzed: done\n");
}

// --- 6. models and textures -------------------------------------------------------------------------------------------
static std::vector<std::string> ImgFiles(const std::wstring& img, const char* ext, size_t most) {
    std::vector<std::string> out;
    std::string d = Get(img);
    if (d.size() < 8 || d.compare(0, 4, "VER2")) return out;
    uint32_t n;
    memcpy(&n, d.data() + 4, 4);
    for (uint32_t i = 0; i < n && out.size() < most; ++i) {
        const char* e = d.data() + 8 + 32 * i;
        uint32_t off;
        uint16_t sz;
        memcpy(&off, e, 4), memcpy(&sz, e + 4, 2);
        std::string name(e + 8, strnlen(e + 8, 24));
        if (name.size() > 4 && !_stricmp(name.c_str() + name.size() - 4, ext) && (uint64_t)(off + sz) * 2048 <= d.size())
            out.push_back(d.substr(off * 2048ull, sz * 2048ull));
    }
    return out;
}

static void Models(const char* game) {
    if (!game) return void(printf("models: skipped (no game folder given)\n"));
    std::wstring img = Utf8ToWide(game) + L"\\models\\player.img";
    std::vector<std::string> dffs = ImgFiles(img, ".dff", 40), txds = ImgFiles(img, ".txd", 40);
    CHECK(!dffs.empty() && !txds.empty());
    int good = 0;
    for (auto& d : dffs) good += rwcheck::WhatIsWrongDff((const uint8_t*)d.data(), d.size()).empty();
    for (auto& t : txds) good += rwcheck::WhatIsWrongTxd((const uint8_t*)t.data(), t.size()).empty();
    CHECK(good == (int)(dffs.size() + txds.size()));  // the game's own pass
    // crafted: a frame name past the game's 24 bytes, a texture level larger than its format, a vertex out of range
    std::string d = dffs[0];
    size_t at = d.find("\xFE\xF2\x53\x02", 0, 4);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) {
        std::string big = d;
        uint32_t size;
        memcpy(&size, big.data() + at + 4, 4);
        uint32_t huge = 200;
        memcpy(&big[at + 4], &huge, 4);
        CHECK(!rwcheck::WhatIsWrongDff((const uint8_t*)big.data(), big.size()).empty());
    }
    std::string t = txds[0];
    size_t lvl = 12 + 12 + 4 + 12 + 12 + 88;  // the first texture's first level size
    if (t.size() > lvl + 4) {
        uint32_t size;
        memcpy(&size, t.data() + lvl, 4);
        size += 4096;
        memcpy(&t[lvl], &size, 4);
        CHECK(!rwcheck::WhatIsWrongTxd((const uint8_t*)t.data(), t.size()).empty());
    }
    // fuzz: never a crash, and a broken one mostly caught
    DWORD t0 = GetTickCount();
    int caught = 0, tries = 0;
    for (int i = 0; GetTickCount() - t0 < 15000 && i < 6000; ++i, ++tries) {
        const std::string& base = i % 2 ? txds[i % txds.size()] : dffs[i % dffs.size()];
        std::string m = Mutate(base);
        std::string why = i % 2 ? rwcheck::WhatIsWrongTxd((const uint8_t*)m.data(), m.size()) : rwcheck::WhatIsWrongDff((const uint8_t*)m.data(), m.size());
        caught += !why.empty();
    }
    printf("models: %d of %d mutated files rejected\n", caught, tries);
    CHECK(caught > tries / 2);
    std::string empty;
    CHECK(!rwcheck::WhatIsWrongDff(nullptr, 0).empty() && !rwcheck::WhatIsWrongTxd((const uint8_t*)empty.data(), 0).empty());
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "id")) return puts(identity::Own().serverId.c_str()), 0;
    const char *game = nullptr, *sig = nullptr, *pub = nullptr;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--game")) game = argv[i + 1];
        if (!strcmp(argv[i], "--sig")) sig = argv[i + 1];
        if (!strcmp(argv[i], "--pub")) pub = argv[i + 1];
    }
    Release(sig, pub);
    Dpapi();
    Friends();
    ListFuzz();
    IniFuzz();
    Models(game);
    printf("%d checks, %d failed\n", g_done, g_bad);
    return g_bad ? 1 : 0;
}
