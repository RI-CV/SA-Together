#include "common/lib/release-sign/ReleaseSign.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstdlib>
#include <cstring>
#include <vector>

#include "common/lib/crypto/Crypto.h"
#include "common/lib/util/Util.h"

namespace coop::release_sign {

namespace {

bool Unhex(const std::string& s, uint8_t* out, size_t n) {
    if (s.size() != n * 2 || s.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    for (size_t i = 0; i < n; ++i) out[i] = (uint8_t)strtol(s.substr(i * 2, 2).c_str(), nullptr, 16);
    return true;
}

bool IsVersion(const std::string& v) {
    return !v.empty() && v.size() <= 16 && v.find_first_not_of("0123456789.") == std::string::npos;
}

}  // namespace

Check Verify(const std::string& text, const std::string& version, Manifest& out, const char* pubHex) {
    out = {};
    if (text.size() > (4u << 20)) return Check::Malformed;
    const std::string mark = "\nsignature ";
    size_t at = text.rfind(mark);
    if (at == std::string::npos) return Check::Malformed;
    std::string sigHex = Trim(text.substr(at + mark.size()));
    uint8_t pub[crypto::kSignPubLen], sig[crypto::kSignLen];
    if (!Unhex(pubHex, pub, sizeof pub) || !Unhex(sigHex, sig, sizeof sig)) return Check::Malformed;
    const std::string body = text.substr(0, at + 1);  // with the line break before "signature"
    if (!crypto::SignatureValid(pub, body.data(), body.size(), sig)) return Check::BadSignature;

    // signed by the maintainer: still read with care
    Manifest m;
    std::vector<std::string> lines = Split(body, '\n');
    if (lines.size() < 3 || Trim(lines[0]) != "SA-Together-release 1") return Check::Malformed;
    for (size_t i = 1; i < lines.size(); ++i) {
        std::string line = lines[i];
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.rfind("version ", 0) == 0) {
            m.version = line.substr(8);
            if (!IsVersion(m.version)) return Check::Malformed;
            continue;
        }
        if (line.rfind("file ", 0) != 0) return Check::Malformed;
        size_t a = line.find(' ', 5), b = a == std::string::npos ? a : line.find(' ', a + 1);
        if (b == std::string::npos) return Check::Malformed;
        Entry e;
        e.sha256 = line.substr(5, a - 5);
        std::string size = line.substr(a + 1, b - a - 1), name = line.substr(b + 1);
        uint8_t digest[32];
        if (!Unhex(e.sha256, digest, sizeof digest) || size.empty() || size.size() > 12 ||
            size.find_first_not_of("0123456789") != std::string::npos || name.empty() || m.files.count(name))
            return Check::Malformed;
        e.size = strtoull(size.c_str(), nullptr, 10);
        m.files[name] = e;
    }
    if (m.version.empty() || m.files.empty()) return Check::Malformed;
    if (m.version != version) return Check::OtherVersion;  // another release's list: it names other files
    out = std::move(m);
    return Check::Ok;
}

Sha256::Sha256() {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0)
        m_alg = alg, m_hash = hash;
    else if (alg)
        BCryptCloseAlgorithmProvider(alg, 0);
}

Sha256::~Sha256() {
    if (m_hash) BCryptDestroyHash(m_hash);
    if (m_alg) BCryptCloseAlgorithmProvider(m_alg, 0);
}

void Sha256::Add(const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    while (m_hash && len) {
        ULONG n = (ULONG)std::min<size_t>(len, 1u << 30);
        BCryptHashData(m_hash, (PUCHAR)p, n, 0);
        p += n, len -= n;
    }
}

std::string Sha256::Hex() {
    uint8_t d[32];
    if (!m_hash || BCryptFinishHash(m_hash, d, sizeof d, 0) != 0) return "";  // never equal to a listed one
    std::string out;
    for (uint8_t b : d) out += Format("%02x", b);
    return out;
}

std::string Sha256Hex(const void* data, size_t len) {
    Sha256 h;
    h.Add(data, len);
    return h.Hex();
}

}  // namespace coop::release_sign
