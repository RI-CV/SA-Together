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

// The version of the installed coop.asi (its version resource, made from COOP_VERSION_STR): "1.2.0", "" without one.
std::string InstalledVersion();

bool Running();  // a gta_sa.exe of this folder runs: its files are in use
bool Launch(DWORD& error);

}  // namespace launcher::game
