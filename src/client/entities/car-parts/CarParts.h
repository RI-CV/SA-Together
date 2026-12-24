#pragma once
// The parts of a car moved, turned and resized (PartAdjust.h), in this game: only what is drawn, the car's collision stays.
// For the parts the game adds to a car (spoilers, skirts, scoops, vents: each hangs on a frame of its own) and those that
// take the place of one of the car's own (wheels, exhausts, bumpers); not for the ones with no model on the car (nitro,
// hydraulics, the stereo).
#include "entities/car-parts/PartAdjust.h"
#include "shared/game/Game.h"

namespace coop::carparts {

bool Adjustable(game::CVehicle* v, int part);  // that part is on the car and can be moved
Adjust Get(game::CVehicle* v, int part);
// which way is outwards for a pair's half on the car's list: -1 the car's left, 1 its right; 0 for a part that is no pair.
// The wheels count as one (their left ones), and so do the two pipes of a car that has its exhaust twice
int Outwards(game::CVehicle* v, int part);
// `part` is the one on the car's list (the left half of a pair; its right half follows, mirrored). Kept while the car
// lives: the game making the part again finds it. False when the part cannot be moved.
bool Set(game::CVehicle* v, int part, const Adjust& a);
void Forget(game::CVehicle* v, int part);  // the part goes: put on again it stands where the game puts it
// all of a car's, for the other games (entities/vehicle: they go with its look), and a copy of another game's car given
// that game's: a part that goes on later is put in its place then
Adjusted AllOf(game::CVehicle* v);
void Show(game::CVehicle* v, const Adjusted& all);

}  // namespace coop::carparts
