#pragma once
#include <string>

namespace coop {
class Ini;
}

namespace coop::coopini {

// The commented coop.ini of a new install. The mod writes it at its first start; the launcher, when the player
// hosts or joins from it before the game has ever run with the mod.
void WriteDefault(const std::wstring& path);

// Up to 2.0.1 F2, F4, F5 and U opened tabs of the F9 window by default and were saved with the rest. They are taken off
// once ([keys] only_f9 marks it); any other key is the player's choice and stays. True when the file has to be saved.
bool DropOldTabKeys(Ini& ini);

// Up to 2.0.4 the host's [connect] vehicle_spawner let every player call any vehicle; 2.1.0's Freeroam mode took its
// place (the Mod Menu as well). The old key gives freeroam its value when freeroam is not there yet, and goes. True when
// the file has to be saved.
bool MoveSpawnerToFreeroam(Ini& ini);

}  // namespace coop::coopini
