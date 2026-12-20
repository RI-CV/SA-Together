#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace coop::launcher::mods {

// The other mods of the game: .asi plugins, CLEO scripts (.cs) and CLEO plugins (.cleo) in the game folder, in its
// folders scripts and cleo and anywhere in modloader. A disabled one keeps its name with ".disabled" after it. The game
// folder's coop.asi is not among them: the start page's switch has it.
//
// Those known to clash with SA:Together are marked, with why (Reason): the launcher says so on its main screen and
// before the game starts, and offers to disable them.
enum class Conflict {
    None,
    Project2dfx,  // SA.Project2DFX.asi, SALodLights.asi, 2dfx.asi: built in now (features/project2dfx), it would be twice
    Samp,         // samp.dll, samp.asi: another multiplayer, in the same places of the game
    Duplicate,    // a coop.asi out of the game folder: SA:Together loaded twice
    Limits,       // Open Limit Adjuster, fastman92 Limit Adjuster: they move the pools SA:Together enlarges too
    CloseCrash,   // frameratevigilante.sa.asi: the game may crash while closing
};

struct Item {
    std::wstring folder;  // "" (the game folder), "scripts", "cleo" or "modloader\..."
    std::wstring file;    // its name without ".disabled"
    bool enabled = true;
    Conflict conflict = Conflict::None;
    std::wstring Path() const;  // where it is now
};

std::vector<Item> List();
std::wstring WindowMod();       // an enabled mod that puts the game in a window itself: its file, else empty
std::vector<Item> Conflicts();  // the enabled ones that clash
// Disables every enabled one that clashes; how many, error and failed for the first that could not be
int DisableConflicts(DWORD& error, std::wstring& failed);
const wchar_t* Label(Conflict c);   // in a word or three
const wchar_t* Reason(Conflict c);  // why
bool SetEnabled(const Item& item, bool on, DWORD& error);
bool Remove(const Item& item, DWORD& error);  // to the recycle bin
// Copies the picked files where the game's loaders look: .asi to the game folder, .cs and .cleo to cleo\. An .asi's
// .ini of the same name next to it goes along (SkyGfx and most plugins read theirs from beside them).
int Add(const std::vector<std::wstring>& files, DWORD& error, std::wstring& failed);

}  // namespace coop::launcher::mods
