#include "common/api/lobby/HostIdentity.h"

#include <windows.h>

#include <cstring>
#include <mutex>
#include <vector>

#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/secret/Secret.h"
#include "common/lib/shared-data/SharedData.h"
#include "common/lib/util/Util.h"

namespace coop::identity {

namespace {

constexpr const char* kSection = "identidad";
constexpr int kFormat = 1;
constexpr const char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr size_t kSigns = 15;  // and one more to check them

std::string Hex(const uint8_t* p, size_t n) {
    std::string out;
    for (size_t i = 0; i < n; ++i) out += Format("%02x", p[i]);
    return out;
}
bool Unhex(const std::string& s, uint8_t* out, size_t n) {
    if (s.size() != n * 2 || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    for (size_t i = 0; i < n; ++i) out[i] = (uint8_t)strtol(s.substr(i * 2, 2).c_str(), nullptr, 16);
    return true;
}
std::string Upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return s;
}

// the first bits of a HMAC over the data, five to a sign
std::string Signs(const char* label, const void* data, size_t len, size_t count) {
    uint8_t mac[64];
    crypto::Hmac(label, strlen(label), data, len, mac);
    std::string out;
    for (size_t i = 0; i < count; ++i) {
        size_t bit = i * 5;
        int two = mac[bit / 8] << 8 | mac[bit / 8 + 1];
        out += kAlphabet[two >> (11 - bit % 8) & 31];
    }
    return out;
}
std::string Check(const std::string& signs) { return Signs("satogether-server-id-check", signs.data(), signs.size(), 1); }
std::string Form(const std::string& s) { return "SAT-" + s.substr(0, 4) + "-" + s.substr(4, 4) + "-" + s.substr(8, 4) + "-" + s.substr(12, 4); }

enum class Kept { Ok, Missing, Damaged, Foreign, NotNow };
constexpr const char* kPassMark = "SATPASE1";

bool Write(const std::wstring& path, const Key& k);

Kept Read(const std::wstring& path, Key& out) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? Kept::Missing : Kept::NotNow;
    }
    Ini ini;
    bool read = false;
    for (int i = 0; i < 5 && !read; ++i)
        if (!(read = ini.Load(path))) Sleep(20);
    if (!read) return Kept::NotNow;
    if (ini.GetInt(kSection, "formato", kFormat) > kFormat) return Kept::NotNow;  // a later version's: not ours to replace
    Key k;
    std::string priv, trust;
    secret::Read r = secret::Reveal(ini.Get(kSection, "clave_privada"), priv);
    if (r == secret::Read::Failed) return Kept::Foreign;
    bool rewrite = r == secret::Read::Plain;  // the first builds' plain key: sealed now
    bool ok = Unhex(priv, k.key.priv, sizeof k.key.priv) && Unhex(ini.Get(kSection, "clave_publica"), k.key.pub, sizeof k.key.pub);
    SecureZeroMemory(priv.data(), priv.size());
    if (!ok) return Kept::Damaged;
    secret::Read t = secret::Reveal(ini.Get(kSection, "secreto_confianza"), trust);
    if (t == secret::Read::Plain && trust.empty()) {  // none yet: made now
        crypto::Random(k.trust, kTrustLen);
        rewrite = true;
    } else if (t == secret::Read::Failed || !Unhex(trust, k.trust, kTrustLen)) {
        LOGW("Identity: the trust secret could not be read, a new one made (passes given before stop working)");
        crypto::Random(k.trust, kTrustLen);
        rewrite = true;
    } else if (t == secret::Read::Plain) {
        rewrite = true;
    }
    SecureZeroMemory(trust.data(), trust.size());
    k.passShared = ini.GetBool(kSection, "pase_compartido");
    static const char kTry[] = "satogether-identity";
    uint8_t sig[crypto::kSignLen];
    crypto::Sign(k.key, kTry, sizeof kTry, sig);
    if (!crypto::SignatureValid(k.key.pub, kTry, sizeof kTry, sig)) return Kept::Damaged;  // not the halves of one pair
    k.serverId = ServerIdOf(k.key.pub);
    if (rewrite && !Write(path, k)) LOGW("Identity: the file could not be sealed now (error %lu)", GetLastError());
    else if (rewrite) LOGI("Identity: the private key and the trust secret are sealed for this Windows user");
    out = k;
    return Kept::Ok;
}


bool Write(const std::wstring& path, const Key& k) {
    std::string text =
        "; Identidad de host de SA:Together. No compartas este archivo: con la clave privada, otra persona puede hacerse pasar por ti.\r\n"
        "; Your SA:Together host identity. Do not share this file: whoever has the private key can pass for you.\r\n"
        "; Lo que se comparte es solo el server_id. Share the server_id only.\r\n\r\n";
    text += Format("[%s]\r\nformato = %d\r\n", kSection, kFormat);
    std::string priv = Hex(k.key.priv, sizeof k.key.priv), trust = Hex(k.trust, kTrustLen);
    std::string sealedKey = secret::Protect(priv), sealedTrust = secret::Protect(trust);
    SecureZeroMemory(priv.data(), priv.size()), SecureZeroMemory(trust.data(), trust.size());
    text += "clave_privada = " + sealedKey + "\r\nclave_publica = " + Hex(k.key.pub, sizeof k.key.pub) + "\r\n";
    text += "server_id = " + k.serverId + "\r\n";
    text += "secreto_confianza = " + sealedTrust + "\r\n";
    text += Format("pase_compartido = %d\r\n", k.passShared ? 1 : 0);
    return WriteFileBytes(path, text.data(), text.size());
}


Key Take() {
    Key key;
    const std::wstring folder = shared_data::Folder(), path = folder + L"host_identity.ini";
    if (folder.empty()) return key;
    shared_data::Lock lock(L"Local\\SA-Together-identity");  // the launcher and the game may both start for the first time
    Kept kept = lock.Held() ? Read(path, key) : Kept::NotNow;
    if (kept == Kept::Ok) return key;
    if (kept == Kept::Damaged && !MoveFileExW(path.c_str(), (folder + L"host_identity.damaged.ini").c_str(), MOVEFILE_REPLACE_EXISTING))
        kept = Kept::NotNow;
    // sealed on another PC or for another Windows user (a copied folder): of no use here, kept aside, never sent
    if (kept == Kept::Foreign && !MoveFileExW(path.c_str(), (folder + L"host_identity.otro-pc.ini").c_str(), MOVEFILE_REPLACE_EXISTING))
        kept = Kept::NotNow;
    if (kept == Kept::NotNow) {
        LOGW("Identity: the file cannot be used now");
        return {};
    }
    EnsureDirectory(folder);
    Key fresh;
    fresh.key = crypto::NewSignKey();
    crypto::Random(fresh.trust, kTrustLen);
    fresh.serverId = ServerIdOf(fresh.key.pub);
    if (!Write(path, fresh) || Read(path, key) != Kept::Ok) {
        LOGW("Identity: the file was not written (error %lu)", GetLastError());
        return {};
    }
    LOGI("Identity: %s", kept == Kept::Damaged   ? "the file was damaged, a new server_id made"
                         : kept == Kept::Foreign ? "the file was sealed on another PC or for another user, a new server_id made"
                                                 : "a server_id made");
    return key;
}


std::mutex g_ownMutex;
Key g_own;
uint64_t g_next = 0, g_checked = 0;
FILETIME g_ownTime{};

FILETIME FileTime() {
    WIN32_FILE_ATTRIBUTE_DATA at{};
    const std::wstring folder = shared_data::Folder();
    if (folder.empty() || !GetFileAttributesExW((folder + L"host_identity.ini").c_str(), GetFileExInfoStandard, &at)) return {};
    return at.ftLastWriteTime;
}

// Reads the file, changes it and writes it, the other program waiting meanwhile
bool Change(void (*change)(Key&)) {
    const std::wstring folder = shared_data::Folder(), path = folder + L"host_identity.ini";
    if (folder.empty()) return false;
    bool ok = false;
    {
        shared_data::Lock lock(L"Local\\SA-Together-identity");
        Key k;
        if (lock.Held() && Read(path, k) == Kept::Ok) {
            change(k);
            ok = Write(path, k);
        }
    }
    std::lock_guard<std::mutex> hold(g_ownMutex);
    g_next = g_checked = 0;  // read anew by the next Own
    return ok;
}

}  // namespace

// The launcher and the game keep it each: a change by the other one (a new trust secret) is seen within two seconds
Key Own() {
    std::lock_guard<std::mutex> hold(g_ownMutex);
    uint64_t now = NowMs();
    if (g_own.Valid() && now - g_checked < 2000) return g_own;
    if (g_own.Valid()) {
        g_checked = now;
        FILETIME t = FileTime();
        if (CompareFileTime(&t, &g_ownTime) == 0) return g_own;
    } else if (now < g_next) {
        return g_own;
    }
    g_own = Take();
    g_ownTime = FileTime();
    g_next = now + 30000, g_checked = now;
    return g_own;
}

bool RegenerateTrust() {
    bool ok = Change([](Key& k) {
        crypto::Random(k.trust, kTrustLen);
        k.passShared = false;
    });
    LOGI("Identity: %s", ok ? "a new trust secret: the passes given before open nothing now" : "the trust secret could not be changed");
    return ok;
}

void MarkPassShared() {
    if (!Own().passShared) Change([](Key& k) { k.passShared = true; });
}

std::string PassOf(const Key& key, const std::string& nickname) {
    if (!key.Valid()) return "";
    return std::string(kPassMark) + " " + key.serverId + " " + Hex(key.trust, kTrustLen) + " " + SanitizeNickname(nickname);
}

bool ParsePass(const std::string& text, Pass& out) {
    out = {};
    std::vector<std::string> words;
    for (const std::string& w : Split(Trim(text), ' '))
        if (!Trim(w).empty()) words.push_back(Trim(w));
    if (words.size() < 3 || words.size() > 4 || words[0] != kPassMark) return false;
    Pass p;
    p.serverId = ParseServerId(words[1]);
    if (p.serverId.empty() || !Unhex(ToLower(words[2]), p.trust, kTrustLen)) return false;
    if (words.size() == 4) {
        p.host = words[3];
        if (Utf8ToWide(p.host).size() < 2 || SanitizeNickname(p.host) != p.host) return false;
    }
    out = p;
    return true;
}

std::string ServerIdOf(const uint8_t pub[crypto::kSignPubLen]) {
    std::string s = Signs("satogether-server-id", pub, crypto::kSignPubLen, kSigns);
    return Form(s + Check(s));
}

std::string ParseServerId(const std::string& text) {
    std::string s = Upper(text);
    std::erase(s, '-');
    if (s.size() != 3 + kSigns + 1 || s.compare(0, 3, "SAT") != 0) return "";
    s = s.substr(3);
    for (char& c : s) {
        c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c;
        if (!c || !strchr(kAlphabet, c)) return "";
    }
    return Check(s.substr(0, kSigns))[0] == s.back() ? Form(s) : "";
}

bool ParseShared(const std::string& text, std::string& serverId, std::string& host) {
    serverId.clear(), host.clear();
    std::vector<std::string> words;
    for (const std::string& w : Split(text, ' '))
        if (!Trim(w).empty()) words.push_back(Trim(w));
    if (words.empty() || words.size() > 2) return false;
    std::string id = ParseServerId(words[0]);
    // an id cut or mistyped is not taken for a nickname
    if (id.empty() && (words.size() == 2 || Upper(words[0]).compare(0, 4, "SAT-") == 0)) return false;
    std::string name = id.empty() || words.size() == 2 ? words.back() : "";
    if (!name.empty() && (Utf8ToWide(name).size() < 2 || SanitizeNickname(name) != name)) return false;
    serverId = id, host = name;
    return true;
}

}  // namespace coop::identity
