#pragma once
// The dirt on a car, seen (2.2.0): the game keeps how dirty each one is (CVehicle::Dirt) but never drew it.
#include "shared/game/Game.h"

namespace coop::cardirt {

bool Shows(game::CVehicle* v);  // its model has the game's dirt on it: the ones that take a paintjob have a paint of their own

}  // namespace coop::cardirt
