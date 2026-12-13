#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "shared/i18n/Lang.h"

namespace launcher::mods {

// The other mods of the game: .asi plugins, CLEO scripts (.cs) and CLEO plugins (.cleo) in the game folder, in its
// folders scripts and cleo and anywhere in modloader. A disabled one keeps its name with ".disabled" after it. The game
// folder's coop.asi is not among them: the home page's switch has it.
//
// Those known to clash with SA:Together are marked, with why (Lang's Reason*): the launcher says so on its home page and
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
std::vector<Item> Conflicts();  // the enabled ones that clash
// Disables every enabled one that clashes; how many, error and failed for the first that could not be
int DisableConflicts(DWORD& error, std::wstring& failed);
S ConflictLabel(Conflict c);   // the list's column
S ConflictReason(Conflict c);  // why, with the label in brackets first
bool SetEnabled(const Item& item, bool on, DWORD& error);
bool Remove(const Item& item, DWORD& error);
// Copies the picked files where the game's loaders look: .asi to the game folder, .cs and .cleo to cleo\. An .asi's
// .ini of the same name next to it goes along (SkyGfx and most plugins read theirs from beside them).
int Add(const std::vector<std::wstring>& files, DWORD& error, std::wstring& failed);

// Mods worth having with SA:Together, under the list: their page opened to download them, installed with Add. One more
// is one more line in RecommendedMods (and its description in Lang).
struct Recommended {
    const wchar_t* title;  // its own name, the same in every language
    S description;
    const wchar_t* url;    // its official page
};
const std::vector<Recommended>& RecommendedMods();

}  // namespace launcher::mods
