#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace launcher::mods {

// The other mods of the game: .asi plugins, CLEO scripts (.cs) and CLEO plugins (.cleo) in the game folder and in its
// folders scripts and cleo. A disabled one keeps its name with ".disabled" after it. coop.asi is not among them: the
// home page's switch has it.
struct Item {
    std::wstring folder;  // "" (the game folder), "scripts" or "cleo"
    std::wstring file;    // its name without ".disabled"
    bool enabled = true;
    std::wstring Path() const;  // where it is now
};

std::vector<Item> List();
bool SetEnabled(const Item& item, bool on, DWORD& error);
bool Remove(const Item& item, DWORD& error);
// Copies the picked files where the game's loaders look: .asi to the game folder, .cs and .cleo to cleo\.
int Add(const std::vector<std::wstring>& files, DWORD& error, std::wstring& failed);

}  // namespace launcher::mods
