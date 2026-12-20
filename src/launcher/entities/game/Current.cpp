#include <windows.h>
#include <tlhelp32.h>

#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "entities/settings/Settings.h"
#include "shared/lib/i18n/Lang.h"

namespace coop::launcher::game {

namespace {
std::wstring g_dir;
Check g_check;
}  // namespace

const std::wstring& CurrentDir() { return g_dir; }
const Check& Current() { return g_check; }

static bool SameText(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }

// The game (an exe in its folder, under any name) or the hosted server (coop\coop-server.exe) is running: they hold the
// mod's files.
bool Running(const std::wstring& dir) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{sizeof pe};
    bool found = false;
    for (BOOL more = Process32FirstW(snap, &pe); more && !found; more = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID == GetCurrentProcessId()) continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!p) continue;
        wchar_t path[MAX_PATH * 2];
        DWORD len = MAX_PATH * 2;
        if (QueryFullProcessImageNameW(p, 0, path, &len)) {
            std::wstring full(path, len);
            size_t slash = full.find_last_of(L'\\');
            found = slash != std::wstring::npos &&
                    (SameText(full.substr(0, slash + 1), dir) || SameText(full, dir + L"coop\\coop-server.exe"));
        }
        CloseHandle(p);
    }
    CloseHandle(snap);
    return found;
}

void Recheck() {
    const settings::Folder* f = settings::Current();
    g_dir = f ? f->path : L"";
    g_check = Inspect(g_dir);
    Language language = SystemLanguage();
    LanguageFromCode(settings::Get().language, language);
    Ini ini;  // the mod it was made from knows no Spanish: its file says nothing of the launcher's language
    if (!g_dir.empty() && !g_check.foreign && ini.Load(CoopDir(g_dir) + L"coop.ini"))
        LanguageFromCode(ToLower(ini.Get("player", "language")), language);
    SetLanguage(language);
}

bool SetModEnabled(bool on, DWORD& error) {
    error = 0;
    std::wstring live = g_dir + L"coop.asi", aside = live + L".disabled";
    bool done = !g_dir.empty() && MoveFileExW((on ? aside : live).c_str(), (on ? live : aside).c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!done) error = GetLastError();
    Recheck();
    return done;
}

void ChooseLanguage(Language language) {
    SetLanguage(language);
    settings::Get().language = LanguageCode(language);
    settings::Save();
    std::wstring path = CoopDir(g_dir) + L"coop.ini";
    Ini ini;
    if (g_dir.empty() || !ini.Load(path)) return;
    ini.Set("player", "language", g_check.foreign && language == Language::Spanish ? "en" : LanguageCode(language));
    ini.Save(path);
}

}  // namespace coop::launcher::game
