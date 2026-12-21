#pragma once
// The player's skin (Skins.cpp): a ped model of the game, one of the mod's skin packs (coop\skinpacks) or one of the
// player's own (coop\skins, entities/skin), worn instead of CJ. The F4 window (widgets/skins-menu) chooses it; it is kept
// in coop.ini, put on again in each game, and the other players see it as they see any model of ours (Progress,
// G_PLAYER_LOOK). In a cutscene it stands in for CJ.
#include <cstdint>
#include <string>
#include <vector>

namespace coop::skins {

enum Group : uint8_t { MEN, WOMEN, GANGS, SERVICE, STORY, PACKS, OWN, PLAYERS, FAVOURITES, GROUPS };  // PLAYERS: the others', here for the
// session (skin::Temporary); FAVOURITES: a tab, no skin's own group

struct Skin {
    int model = 0;     // the game's ped model (0 for an own skin: its number is given when it loads)
    Group group = MEN;
    std::string name;  // as the list shows it: the model's name in the game's files, an own skin's label or file name
    std::string file;  // an own skin's name (its files in coop\skins), a pack's "pack/name", empty for the game's
    std::string pack;  // the title over its rows: a pack's name and authors, an own skin's category
    std::wstring portrait;  // an own skin's picture (skin::OwnAbout), empty for none
    std::string special;    // a story character's file in gta3.img (STORY: loaded into a special slot, 290-299)
};

const char* GroupName(Group g);
// the game's ordinary people (7-288: no CJ), by model, the story's characters, then the packs' skins and the player's own
const std::vector<Skin>& List();
// the own skins' and the packs' folders read anew (the window opens)
void Rescan();
// true: skins that came from another player (features/skin-share) are in the list now, the rows moved
bool Refresh();
// the model it is in, an own skin loaded now; -1: it would not load (why says why). A story character only if it is in
// memory already (load: it is loaded now, into a free special slot)
int ModelOf(const Skin& s, std::string* why = nullptr, bool load = false);
// the player's favourites, kept in coop.ini
bool IsFavourite(const Skin& s);
void SetFavourite(const Skin& s, bool on);
// the one our player wears by choice
bool IsChosen(const Skin& s);
bool AnyChosen();
// why our player cannot change now, empty: it can
std::string WhyNot();
// puts it on now and keeps it (null: CJ again); false: why says why
bool Wear(const Skin* s, std::string& why);
// the own skins the window loaded to show and nobody wears are taken out of memory, but the one it shows now (none:
// the window closed)
void LetUnusedGo(const Skin* shown = nullptr);

}  // namespace coop::skins
