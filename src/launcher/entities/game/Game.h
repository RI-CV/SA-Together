#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "shared/lib/i18n/Lang.h"

namespace coop::launcher::game {

enum class Exe { Missing, Us10, Us10Compact, Other };
// Original: the game's own vorbisFile.dll, nothing loads ASI plugins yet
enum class Loader { Missing, Original, Present };

// There from the first file the launcher puts in to the last one (features/update). coop.asi is the first: after an
// installation that broke off the launcher took the mod for whole, said "All set" and never got the rest (18.12.2026)
inline constexpr const wchar_t* kUnfinished = L"coop\\launcher-unfinished.txt";

struct Check {
    bool files = false;         // the game's own files (models\gta3.img): some builds call their exe otherwise (#54)
    std::wstring exe;           // the exe's file name
    Exe exeKind = Exe::Missing;
    Loader loader = Loader::Missing;
    bool ourLoader = false;     // the loader in place is SA:Together's or SA:COOP's: an update may renew it
    bool oldOursOverOther = false;  // the old install.bat renamed another loader to vorbisHooked.dll and put ours instead
    std::string mod;            // the version of coop.asi; empty when it is not there, "?" when unknown or not whole
    bool disabled = false;      // it is there as coop.asi.disabled: the game starts without it
    bool foreign = false;       // the mod there is SA:COOP: its versions are 0.x, SA:Together's begin with 1.0
    bool scaled = false;        // Windows enlarges the screen and the exe has no setting for it (NeedsDisplayFix)
    bool samp = false;          // SA-MP: the mod turns itself off under it
    bool inModloader = false;   // coop.asi under modloader: the mod closes the game from there
    bool writable = false;      // the launcher may write there (Program Files needs administrator rights)
    uint64_t freeBytes = 0;
};

Check Inspect(const std::wstring& dir);
// folders with the game in the usual places: next to the launcher, the installer's and Steam's registry keys, drives
std::vector<std::wstring> Find();
std::wstring UserFiles(const std::wstring& dir);  // the folder of the saves, with a trailing backslash
inline std::wstring CoopDir(const std::wstring& dir) { return dir + L"coop\\"; }
std::wstring ExeVersion(const std::wstring& file);  // a file's ProductVersion ("0.3.5"), empty without one

// The current copy of the game (launcher.ini) and what Inspect found in it last. Recheck also takes the mod's language
// from its coop.ini, else the one chosen in the launcher.
const std::wstring& CurrentDir();
const Check& Current();
void Recheck();
// coop.asi renamed to coop.asi.disabled (the ASI loaders take only *.asi) and back: the game without the mod
bool SetModEnabled(bool on, DWORD& error);
// install.bat's work: the game's vorbisFile.dll kept as vorbisHooked.dll and coop\loader\vorbisFile.dll put in its place;
// a loader of ours already there is replaced by the package's when that one differs. False: error says why.
bool PutLoader(const std::wstring& dir, DWORD& error);
bool LoaderStale(const std::wstring& dir);  // ours, and the package has another build of it

// «Cannot find 1920x1080x32 video mode»: with the screen enlarged in Windows (125 %, 150 %) the game is told a smaller screen
// and looks for a mode of that size, which no display has. Windows tells it the truth with the compatibility setting
// HIGHDPIAWARE, kept for each exe in the user's registry.
int ScreenScale();                       // of the main screen, in percent
bool DisplayFixed(const std::wstring& exe);
bool FixDisplay(const std::wstring& exe, bool on);  // its other settings stay

void ChooseLanguage(Language language);  // for the launcher and for the mod of the current folder
// The game (an exe in its folder, under any name) or its hosted server (coop\coop-server.exe) runs: they hold the mod's
// files.
bool Running(const std::wstring& dir);

}  // namespace coop::launcher::game
