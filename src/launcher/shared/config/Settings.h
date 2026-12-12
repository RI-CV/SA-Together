#pragma once
#include <string>

#include "shared/i18n/Lang.h"

namespace launcher {

// The repository whose GitHub releases the launcher offers
constexpr const wchar_t* kReleasesApi =
    L"https://api.github.com/repos/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases?per_page=100";

// The game folder: the launcher's own when gta_sa.exe is there, else the one picked before (it may run from Downloads).
std::wstring GameDir();      // with a trailing backslash
std::wstring CoopDir();      // GameDir() + "coop\"
std::wstring CoopIni();
std::wstring LauncherExe();  // this exe's own path
bool RunsFromGameDir();
bool HasGameExe(const std::wstring& dir);
// Takes a folder with gta_sa.exe for the game's, remembers it and reads the settings again. False without gta_sa.exe.
bool SetGameDir(const std::wstring& dir);

namespace settings {

// The language: coop\coop.ini's [player] language (the mod's own), else the launcher's last choice, else the system's.
// The launcher's own file (%LOCALAPPDATA%\SA-Together\launcher.ini) keeps the game folder and the language while the
// mod is not installed: no coop folder is made beside a launcher run from Downloads.
void Load();
Lang Language();
void SetLanguage(Lang lang);  // saved at once; into coop.ini too when the mod is installed (it reads it at its start)
bool CloseOnPlay();
void SetCloseOnPlay(bool on);

}  // namespace settings
}  // namespace launcher
