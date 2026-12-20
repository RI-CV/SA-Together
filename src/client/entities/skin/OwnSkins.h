#pragma once
// The players' own skins and the mod's skin packs (OwnSkins.cpp): coop\skins\<name>.dff with <name>.txd, and the same in
// coop\skinpacks\<pack>\, each loaded when first needed into a model number this game leaves free. The other games know
// one by its key (G_PLAYER_LOOK): a game with the same files shows it, one without shows the game's ped of that name, else
// CJ in his clothes. The game's process step or the overlay only.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace coop::skin {

// the folder's skins (a .dff with a .txd of the same name), by name in lower case, sorted; read anew when fresh
const std::vector<std::string>& OwnNames(bool fresh = false);
// that skin is here: in the folder, the packs, or another player's for this game (Temporary)
bool Listed(const std::string& key);
// the own skins the other players wear now, by player: what our game may have to download (features/skin-share)
const std::map<uint8_t, std::string>& Worn();
void SetWorn(uint8_t id, const std::string& name);  // empty: none
// the name may be a skin's file: what another game sends is checked by it before it is made a path
bool SafeName(const std::string& name);
// its files (.dff, .txd, .ini, its portrait), an empty path for none
constexpr int kFiles = 4;
std::array<std::wstring, kFiles> FilesOf(const std::string& name);
std::wstring OwnFolder();
// The skins the other players wear that our folder has not, sorted: kept in coop\skins-temp while the session lasts,
// shown on their players, not given on and not ours to wear until kept
std::wstring TemporaryFolder();
const std::vector<std::string>& Temporary();
// its files go to our folder for good; false: why says why
bool Keep(const std::string& name, std::string& why);
// its files were put into our folder, or the temporary one, by the mod (features/skin-share): it is in the list at once
void Arrived(const std::string& name, bool temporary);
// the session ended: nobody wears anything, the temporary ones are in no list (their files are skin-share's to delete)
void ForgetPlayers();
int Arrivals();  // the lists' changes by these: a list made before one is old
// the mod's skin packs (coop\skinpacks\<pack>\), the same way as "pack/name", read with OwnNames
const std::vector<std::string>& PackSkins();
// What an own skin's <name>.ini says of it (SA:United's packs have one: [skin] label, label_ru, portrait; category is
// ours: the title its rows go under in the window). Empty where it says nothing or there is none.
struct OwnAbout {
    std::string label, category;
    std::wstring portrait;  // the path of its picture, kPortrait x kPortrait pixels of RGBA
};
constexpr int kPortrait = 96;
OwnAbout AboutOwn(const std::string& name);
// the model that skin (a name, or a pack's "pack/name") is in, loaded now when it is not; -1: no such skin, or it would
// not load (why says why)
int OwnModel(const std::string& key, std::string* why = nullptr);
// the key of the own or pack skin loaded in that model, empty when it is none
std::string OwnName(int model);
// a model number given to an own skin (loaded or not): never asked of the streaming, it has nothing on the disc
bool IsOwn(int model);
// the game's ordinary ped of that name (peds.ide, 7-288; a pack's skin by the name after its pack), -1: none
int StandardModel(const std::string& key);
// own skins nothing wears and nothing shows are taken out of memory, all but keep
void LetUnusedGo(const std::string& keep, const std::string& shown = "");
// the game closes, its peds gone: every own skin out of memory while RenderWare is up (Module::OnGameExit)
void LetAllGo();

}  // namespace coop::skin
