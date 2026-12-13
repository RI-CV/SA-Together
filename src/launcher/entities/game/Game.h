#pragma once
#include <windows.h>

#include <string>

namespace launcher::game {

bool ExeFound();  // gta_sa.exe next to the launcher

enum class ModState { Enabled, Disabled, Missing };
// coop.asi loaded by the game, or set aside as coop.asi.disabled (the ASI loaders take only *.asi)
ModState State();
std::wstring AsiPath();
std::wstring DisabledAsiPath();
bool SetModEnabled(bool on, DWORD& error);
// coop.asi (or coop.asi.disabled) and the coop folder: else the launcher offers the first installation
bool ModInstalled();

// An ASI loader that loads coop.asi, as install.bat sees it: a vorbisFile.dll that is not the game's own (Ultimate ASI
// Loader, Widescreen Fix's, ours with the original kept as vorbisHooked.dll) or a dinput8.dll.
bool AsiLoaderPresent();
// install.bat's work: the game's vorbisFile.dll kept as vorbisHooked.dll, coop\loader\vorbisFile.dll put in its place
bool InstallAsiLoader(DWORD& error);
// SA:Together's loader already in place as vorbisFile.dll: replaced by the package's coop\loader\vorbisFile.dll when
// that one differs (an update brings its fixes). Another loader or the game's own DLL is left alone. True: replaced.
bool RefreshAsiLoader();

// The version of the installed coop.asi (its version resource, made from COOP_VERSION_STR): "1.2.0", "" without one.
std::string InstalledVersion();

bool Running();  // a gta_sa.exe of this folder runs: its files are in use
bool Launch(DWORD& error);

}  // namespace launcher::game
