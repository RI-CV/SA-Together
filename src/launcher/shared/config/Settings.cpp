#include "shared/config/Settings.h"

#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"

namespace launcher {

std::wstring GameDir() { return coop::ModuleDir(); }
std::wstring CoopDir() { return GameDir() + L"coop\\"; }
std::wstring CoopIni() { return CoopDir() + L"coop.ini"; }

namespace settings {

namespace {
Lang g_language = Lang::EN;
bool g_closeOnPlay = false;

void Save(const char* section, const char* key, const std::string& value) {
    coop::Ini ini;
    ini.Load(CoopIni());  // a missing file starts empty
    ini.Set(section, key, value);
    coop::EnsureDirectory(CoopDir());
    ini.Save(CoopIni());
}
}  // namespace

void Load() {
    coop::Ini ini;
    ini.Load(CoopIni());
    if (!LangFromCode(coop::ToLower(ini.Get("player", "language")), g_language)) g_language = SystemLang();
    g_closeOnPlay = ini.GetBool("launcher", "close_on_play", false);
    SetCurrentLang(g_language);
}

Lang Language() { return g_language; }

void SetLanguage(Lang lang) {
    g_language = lang;
    SetCurrentLang(lang);
    Save("player", "language", LangCode(lang));
}

bool CloseOnPlay() { return g_closeOnPlay; }

void SetCloseOnPlay(bool on) {
    g_closeOnPlay = on;
    Save("launcher", "close_on_play", on ? "1" : "0");
}

}  // namespace settings
}  // namespace launcher
