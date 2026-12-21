#pragma once
// The signature of a release (2.0.3): the launcher installs only files a release's signed list names. The list goes
// beside the archive as SA-Together-vX.Y.Z.sig, made by tools/sign_release.py with a key that never leaves the
// maintainer's PC; the launcher holds its public half. The launcher takes only the files that differ out of the archive
// (HTTP ranges), so it is the list that is signed, with each file's SHA-256 and size, and every file is checked against it
// before it is put in place.
//
//     SA-Together-release 1
//     version 2.0.3
//     file <sha256 hex> <size> <name in the archive>
//     ...
//     signature <128 hex digits>     Ed25519 (crypto::Sign) over every byte before this line
#include <cstdint>
#include <map>
#include <string>

namespace coop::release_sign {

// The maintainer's public key (tools/sign_release.py --new-key prints it)
constexpr const char* kPublicKey = "cdae7159f7ee560a3f5dd59fe1b5559cc1dcf77b300c86ed785c8067cdfb3d12";

struct Entry {
    uint64_t size = 0;
    std::string sha256;  // 64 small hex digits
};

struct Manifest {
    std::string version;
    std::map<std::string, Entry> files;  // by the name in the archive
};

enum class Check { Ok, Malformed, BadSignature, OtherVersion };
// pubHex: kPublicKey, other keys in tests
Check Verify(const std::string& text, const std::string& version, Manifest& out, const char* pubHex = kPublicKey);

// SHA-256 a piece at a time (Windows' own, bcrypt)
class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    void Add(const void* data, size_t len);
    std::string Hex();  // once, at the end

private:
    void* m_alg = nullptr;
    void* m_hash = nullptr;
};
std::string Sha256Hex(const void* data, size_t len);

}  // namespace coop::release_sign
