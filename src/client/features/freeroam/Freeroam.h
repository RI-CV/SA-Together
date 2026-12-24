#pragma once
// The game's side of the Freeroam mode's Mod Menu (2.1.0; Freeroam.cpp): what each item does in this game, and the ramps,
// heals and stars of G_FREEROAM. The rules and the limits are entities/freeroam/FreeroamRules.h; the menu
// widgets/mod-menu. Every function says why not in `error` and does nothing then.
#include <cstdint>
#include <string>
#include <vector>

#include "entities/car-parts/PartAdjust.h"
#include "entities/freeroam/FreeroamRules.h"

namespace coop::fr {

// ---- our vehicle: repair, upright, the workshop (the car we drive)
bool Repair(std::string& error);
bool Flip(std::string& error);
// the car we drive for the workshop, its model and type; false with the reason
bool Tunable(std::string& error, int* model = nullptr);
int FittedPart(int group);  // a part of that group on it (FreeroamRules' PartGroup), -1 none
bool PartOn(int part);      // that part is on it
bool PartIsStandard(int part);  // a mod shop of the game offers it for this car
bool FitPart(int part, std::string& error);
bool RemovePart(int group, std::string& error);  // every part of the group
// the parts on it the player can move, turn and resize (entities/car-parts), as its list has them
std::vector<int> AdjustableParts();
carparts::Adjust PartAdjust(int part);
int PartOutwards(int part);  // carparts::Outwards
bool AdjustPart(int part, const carparts::Adjust& a, std::string& error);
int CarColour(int which);  // 0 primary, 1 secondary; -1 no car
bool SetCarColour(int which, int colour, std::string& error);
int Paintjob();                                   // -1 none
bool SetPaintjob(int index, std::string& error);  // 0..2, -1 takes it off
int CarDirt();                                    // 0 clean .. freeroam::kMaxDirt; the roads and the rain go on changing it
bool DirtShows();                                 // cardirt::Shows
bool SetCarDirt(int level, std::string& error);

// ---- ramps ahead of our vehicle (or of us on foot), in every game
bool Ramp(std::string& error);
void ClearOurRamps();
int OurRamps();

// ---- teleports: a place of kPlaces (its ground checked, else back to the last safe spot)
bool GoToPlace(int index, std::string& error);
bool Teleporting();

// ---- players: heal and stars (ours, or another's from the host), the camera on another player
bool Heal(uint8_t who, bool armour, std::string& error);
int Stars();
bool SetStars(uint8_t who, int stars, std::string& error);
bool Spectate(uint8_t who, std::string& error);
void StopSpectating();
uint8_t Spectating();  // 0xFF: nobody

// ---- the free camera within freeroam::kFreeCamRange of our player; hideHud: the game's HUD and radar and ours off
bool StartFreeCam(bool hideHud, std::string& error);
void StopFreeCam();
bool FreeCamOn();
bool FreeCamKey(int vk);  // a key the free camera takes from the game while it flies
void MenuTakesKeys(bool open);  // the menu is open: its arrows are not the camera's

// ---- CJ's figures and weapons
float StatValue(const freeroam::Stat& s);
bool SetStat(const freeroam::Stat& s, float value, std::string& error);
bool GiveWeapon(int type, int ammo, std::string& error);
bool RemoveWeapon(int type, std::string& error);
void RemoveAllWeapons();
bool HasWeapon(int type, int* ammo = nullptr);
bool RefillWeapons(std::string& error);

// ---- traffic and people of our game: percent of the game's (or its mission's) density
int PedPercent();
int CarPercent();
void SetPedPercent(int percent);
void SetCarPercent(int percent);

}  // namespace coop::fr
