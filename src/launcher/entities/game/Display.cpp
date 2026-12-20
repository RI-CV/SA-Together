#include <windows.h>

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"

namespace coop::launcher::game {

namespace {
constexpr wchar_t kLayers[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
constexpr char kAware[] = "HIGHDPIAWARE";
constexpr DWORD kNative = 0x00010000;  // RRF_SUBKEY_WOW6464KEY, which the headers give only to Windows 10 programs

std::wstring Layers(HKEY root, const std::wstring& exe) {
    wchar_t buf[512] = {};
    DWORD size = sizeof buf - sizeof(wchar_t);
    return RegGetValueW(root, kLayers, exe.c_str(), RRF_RT_REG_SZ | kNative, nullptr, buf, &size) == ERROR_SUCCESS ? buf : L"";
}

// "~ WINXPSP2 HIGHDPIAWARE" without our word
std::string Others(const std::wstring& layers) {
    std::string out;
    for (const std::string& word : Split(WideToUtf8(layers), ' '))
        if (!word.empty() && word != "~" && word != kAware) out += " " + word;
    return out;
}
}  // namespace

int ScreenScale() {
    // the screen's own scale now: GetDeviceCaps keeps the one of the sign-in
    using DpiForMonitor = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static const auto ask = (DpiForMonitor)(void*)GetProcAddress(LoadLibraryW(L"shcore.dll"), "GetDpiForMonitor");  // Windows 8.1 and on
    UINT x = 0, y = 0;
    if (ask && SUCCEEDED(ask(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), 0, &x, &y)) && x) return MulDiv((int)x, 100, 96);
    HDC dc = GetDC(nullptr);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return MulDiv(dpi, 100, 96);
}

bool DisplayFixed(const std::wstring& exe) {
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        if (Layers(root, exe).find(L"HIGHDPIAWARE") != std::wstring::npos) return true;
    return false;
}

bool FixDisplay(const std::wstring& exe, bool on) {
    std::string words = Others(Layers(HKEY_CURRENT_USER, exe));
    if (on) words += std::string(" ") + kAware;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kLayers, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    LONG r;
    if (words.empty()) {
        r = RegDeleteValueW(key, exe.c_str());
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    } else {
        std::wstring value = Utf8ToWide("~" + words);
        r = RegSetValueExW(key, exe.c_str(), 0, REG_SZ, (const BYTE*)value.c_str(), (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

}  // namespace coop::launcher::game
