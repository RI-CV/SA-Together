#pragma once
#include <string>

#include "shared/i18n/Lang.h"

namespace launcher {

// The repository whose GitHub releases the launcher offers
constexpr const wchar_t* kReleasesApi =
    L"https://api.github.com/repos/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases?per_page=100";

// The launcher lies in the game folder, next to gta_sa.exe and coop.asi.
std::wstring GameDir();  // with a trailing backslash
std::wstring CoopDir();  // GameDir() + "coop\"
std::wstring CoopIni();

namespace settings {

// From coop\coop.ini: the mod's own [player] language (the system's language when it has none) and [launcher].
void Load();
Lang Language();
void SetLanguage(Lang lang);  // saved at once, the mod reads it at its next start
bool CloseOnPlay();
void SetCloseOnPlay(bool on);

}  // namespace settings
}  // namespace launcher
