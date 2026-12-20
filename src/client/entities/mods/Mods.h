#pragma once
// The vehicles, models and textures modloader gives this game (Mods.cpp), by mod: what another player needs to see and
// drive the same. Read once, from the folder as the game started with it.
#include <cstdint>
#include <map>
#include <string>

namespace coop::mods {

struct File {
    uint32_t size = 0;
    bool vehicle = false;  // a vehicle's model or textures, or the vehicles' data
};
using Files = std::map<std::string, File>;  // by file name in small letters: where in the mod it lies means nothing to modloader
using List = std::map<std::string, Files>;  // by the mod's folder

void Start();        // reads them on a thread of its own
const List& Read();  // waits for it

}  // namespace coop::mods
