#include "entities/game/Game.h"

#include <tlhelp32.h>

#include <algorithm>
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

bool ModInstalled() {
    DWORD a = GetFileAttributesW(CoopDir().c_str());
    return State() != ModState::Missing && a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

namespace {
// The game's own vorbisFile.dll names itself in lower case inside ("vorbisfile.dll"); a loader in its place does not.
bool GamesOwnVorbis(const std::wstring& path) {
    std::vector<uint8_t> bytes;
    if (!coop::ReadFileBytes(path, bytes)) return false;
    static const char kName[] = "vorbisfile.dll";
    return std::search(bytes.begin(), bytes.end(), kName, kName + sizeof kName - 1) != bytes.end();
}

// SA:Together's loader (src/loader), by the description in its version resource (UTF-16), whatever its version
bool OurLoader(const std::vector<uint8_t>& bytes) {
    static const wchar_t kDesc[] = L"SA:Together ASI plugin loader";
    auto from = (const uint8_t*)kDesc, to = from + (sizeof kDesc - sizeof(wchar_t));
    return std::search(bytes.begin(), bytes.end(), from, to) != bytes.end();
}
}  // namespace

bool RefreshAsiLoader() {
    std::wstring vorbis = GameDir() + L"vorbisFile.dll", ours = CoopDir() + L"loader\\vorbisFile.dll";
    std::vector<uint8_t> now, fresh;
    if (!coop::ReadFileBytes(vorbis, now) || !coop::ReadFileBytes(ours, fresh)) return false;
    if (!OurLoader(now) || now == fresh) return false;  // the game's own, another loader, or already this one
    return CopyFileW(ours.c_str(), vorbis.c_str(), FALSE) != 0;
}

bool AsiLoaderPresent() {
    std::wstring dir = GameDir();
    if (coop::FileExists(dir + L"dinput8.dll")) return true;
    std::wstring vorbis = dir + L"vorbisFile.dll";
    if (!coop::FileExists(vorbis)) return false;
    return !GamesOwnVorbis(vorbis);
}

bool InstallAsiLoader(DWORD& error) {
    error = 0;
    std::wstring dir = GameDir(), vorbis = dir + L"vorbisFile.dll", hooked = dir + L"vorbisHooked.dll";
    std::wstring ours = CoopDir() + L"loader\\vorbisFile.dll";
    if (!coop::FileExists(ours) || !coop::FileExists(vorbis) || !GamesOwnVorbis(vorbis)) return error = ERROR_FILE_NOT_FOUND, false;
    if (coop::FileExists(hooked) && !DeleteFileW(hooked.c_str())) return error = GetLastError(), false;
    if (!MoveFileW(vorbis.c_str(), hooked.c_str())) return error = GetLastError(), false;
    if (!CopyFileW(ours.c_str(), vorbis.c_str(), FALSE)) {
        error = GetLastError();
        MoveFileW(hooked.c_str(), vorbis.c_str());
        return false;
    }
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
