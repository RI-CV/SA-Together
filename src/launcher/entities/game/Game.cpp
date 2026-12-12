#include "entities/game/Game.h"

#include <tlhelp32.h>

#include <vector>

#include "common/lib/util/Util.h"
#include "shared/config/Settings.h"

namespace launcher::game {

namespace {
std::wstring ExePath() { return GameDir() + L"gta_sa.exe"; }
}  // namespace

bool ExeFound() { return coop::FileExists(ExePath()); }

std::wstring AsiPath() { return GameDir() + L"coop.asi"; }
std::wstring DisabledAsiPath() { return GameDir() + L"coop.asi.disabled"; }

ModState State() {
    if (coop::FileExists(AsiPath())) return ModState::Enabled;
    if (coop::FileExists(DisabledAsiPath())) return ModState::Disabled;
    return ModState::Missing;
}

bool SetModEnabled(bool on, DWORD& error) {
    error = 0;
    ModState s = State();
    if (s == ModState::Missing) return error = ERROR_FILE_NOT_FOUND, false;
    if ((s == ModState::Enabled) == on) return true;
    const std::wstring& from = on ? DisabledAsiPath() : AsiPath();
    const std::wstring& to = on ? AsiPath() : DisabledAsiPath();
    if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return error = GetLastError(), false;
    return true;
}

std::string InstalledVersion() {
    std::wstring path = State() == ModState::Disabled ? DisabledAsiPath() : AsiPath();
    DWORD handle = 0, size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return {};
    std::vector<uint8_t> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return {};
    VS_FIXEDFILEINFO* info = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", (void**)&info, &len) || !info) return {};
    return std::to_string(HIWORD(info->dwFileVersionMS)) + "." + std::to_string(LOWORD(info->dwFileVersionMS)) + "." +
           std::to_string(HIWORD(info->dwFileVersionLS));
}

bool Running() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    bool found = false;
    std::wstring mine = ExePath();
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, L"gta_sa.exe")) continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!p) {
            found = true;  // one we may not look into: better safe
            break;
        }
        wchar_t path[MAX_PATH * 2];
        DWORD n = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(p, 0, path, &n)) found = !_wcsicmp(path, mine.c_str());
        else found = true;
        CloseHandle(p);
    }
    CloseHandle(snap);
    return found;
}

bool Launch(DWORD& error) {
    error = 0;
    std::wstring exe = ExePath(), dir = GameDir();
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
        return error = GetLastError(), false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace launcher::game
