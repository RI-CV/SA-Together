#include "shared/config/Settings.h"

#include <windows.h>

#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"

namespace launcher {

namespace {

std::wstring g_gameDir;

std::wstring WithSlash(std::wstring dir) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir;
}

std::wstring OwnIni() {
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    std::wstring dir = n && n < MAX_PATH ? WithSlash(base) : coop::ModuleDir();
    return dir + L"SA-Together\\launcher.ini";
}

void SaveOwn(const char* key, const std::string& value) {
    coop::Ini ini;
    std::wstring path = OwnIni();
    ini.Load(path);
    ini.Set("launcher", key, value);
    coop::EnsureDirectory(path.substr(0, path.find_last_of(L'\\')));
    ini.Save(path);
}

bool DirExists(const std::wstring& dir) {
    DWORD a = GetFileAttributesW(dir.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

}  // namespace

std::wstring GameDir() { return g_gameDir.empty() ? coop::ModuleDir() : g_gameDir; }
std::wstring CoopDir() { return GameDir() + L"coop\\"; }
std::wstring CoopIni() { return CoopDir() + L"coop.ini"; }

std::wstring LauncherExe() {
    wchar_t path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 2);
    return std::wstring(path, n);
}

bool RunsFromGameDir() { return !_wcsicmp(coop::ModuleDir().c_str(), GameDir().c_str()); }

bool HasGameExe(const std::wstring& dir) { return coop::FileExists(WithSlash(dir) + L"gta_sa.exe"); }

bool SetGameDir(const std::wstring& dir) {
    if (!HasGameExe(dir)) return false;
    g_gameDir = WithSlash(dir);
    SaveOwn("game_dir", coop::WideToUtf8(g_gameDir));
    settings::Load();
    return true;
}

namespace settings {

namespace {
Lang g_language = Lang::EN;
bool g_closeOnPlay = false;

void SaveCoop(const char* section, const char* key, const std::string& value) {
    coop::Ini ini;
    ini.Load(CoopIni());
    ini.Set(section, key, value);
    ini.Save(CoopIni());
}
}  // namespace

void Load() {
    coop::Ini own;
    own.Load(OwnIni());
    if (g_gameDir.empty()) {  // the first call: where is the game
        std::wstring remembered = coop::Utf8ToWide(own.Get("launcher", "game_dir"));
        if (!HasGameExe(coop::ModuleDir()) && !remembered.empty() && HasGameExe(remembered)) g_gameDir = WithSlash(remembered);
        else g_gameDir = coop::ModuleDir();
    }
    coop::Ini ini;
    ini.Load(CoopIni());
    if (!LangFromCode(coop::ToLower(ini.Get("player", "language")), g_language) &&
        !LangFromCode(coop::ToLower(own.Get("launcher", "language")), g_language))
        g_language = SystemLang();
    g_closeOnPlay = ini.GetBool("launcher", "close_on_play", false);
    SetCurrentLang(g_language);
}

Lang Language() { return g_language; }

void SetLanguage(Lang lang) {
    g_language = lang;
    SetCurrentLang(lang);
    SaveOwn("language", LangCode(lang));
    if (DirExists(CoopDir())) SaveCoop("player", "language", LangCode(lang));
}

bool CloseOnPlay() { return g_closeOnPlay; }

void SetCloseOnPlay(bool on) {
    g_closeOnPlay = on;
    if (DirExists(CoopDir())) SaveCoop("launcher", "close_on_play", on ? "1" : "0");
}

}  // namespace settings
}  // namespace launcher
