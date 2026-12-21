#include "common/lib/secret/Secret.h"

#include <windows.h>
#include <dpapi.h>

#include <cstring>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"

namespace coop::secret {

namespace {

// mixed into every seal: a blob of another program of this user is no value of ours
DATA_BLOB Entropy() {
    static char kEntropy[] = "SA-Together-secret-1";
    return {(DWORD)(sizeof kEntropy - 1), (BYTE*)kEntropy};
}

int Digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

bool IsProtected(const std::string& stored) { return stored.rfind(kPrefix, 0) == 0; }

std::string Protect(const std::string& plain) {
    if (plain.empty()) return "";
    DATA_BLOB in{(DWORD)plain.size(), (BYTE*)plain.data()}, entropy = Entropy(), out{};
    if (!CryptProtectData(&in, L"SA-Together", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        LOGW("Secret: Windows did not seal a value (error %lu): it stays as it was", GetLastError());
        return plain;
    }
    std::string text = kPrefix;
    for (DWORD i = 0; i < out.cbData; ++i) text += Format("%02x", out.pbData[i]);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return text;
}

Read Reveal(const std::string& stored, std::string& out) {
    out.clear();
    if (!IsProtected(stored)) return out = stored, Read::Plain;
    std::string hex = stored.substr(strlen(kPrefix));
    if (hex.empty() || hex.size() % 2 || hex.size() > 64 * 1024) return Read::Failed;
    std::string blob(hex.size() / 2, '\0');
    for (size_t i = 0; i < blob.size(); ++i) {
        int hi = Digit(hex[2 * i]), lo = Digit(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return Read::Failed;
        blob[i] = (char)(hi << 4 | lo);
    }
    DATA_BLOB in{(DWORD)blob.size(), (BYTE*)blob.data()}, entropy = Entropy(), plain{};
    if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        LOGW("Secret: a sealed value does not open here (error %lu): another PC's or user's, or damaged", GetLastError());
        return Read::Failed;
    }
    out.assign((const char*)plain.pbData, plain.cbData);
    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return Read::Protected;
}

std::string RevealOrEmpty(const std::string& stored) {
    std::string out;
    Reveal(stored, out);
    return out;
}

}  // namespace coop::secret
