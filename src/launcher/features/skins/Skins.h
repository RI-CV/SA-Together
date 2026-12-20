#pragma once
#include <windows.h>

#include <string>
#include <vector>

namespace coop::launcher::skins {

// The player's own skins of the mod: a .dff and a .txd of one name in coop\skins (the F4 window's own tab, sent to the
// other players). Set aside ones wait in coop\skins-disabled, where the mod does not look.
struct Item {
    std::wstring name;  // without the extension
    bool enabled = true;
    bool complete = true;  // its .txd is there
};

std::wstring Folder();
std::vector<Item> List();
std::wstring PathOf(const Item& item, const wchar_t* ext);  // its .dff or .txd, where it is now

struct AddResult {
    int added = 0;
    std::vector<std::wstring> missingTxd;
    DWORD error = 0;
    std::wstring failed;
};
AddResult AddFiles(const std::vector<std::wstring>& files);  // .dff and .txd picked: each .dff with the .txd beside it
AddResult AddFolder(const std::wstring& dir);                // every .dff of the folder with its .txd

bool SetEnabled(const Item& item, bool on, DWORD& error);
bool Remove(const Item& item, DWORD& error);  // to the recycle bin

}  // namespace coop::launcher::skins
