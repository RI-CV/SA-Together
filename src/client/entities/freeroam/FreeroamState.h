#pragma once
// What several slices read of the Freeroam mode (2.1.0): the world's state the host sends (features/cheats keeps it), the
// clock it stopped (features/time-weather holds it), and our own density on top of the game's (features/freeroam writes
// it, features/story/missions sends the base of it). FreeroamRules.h has the rules themselves.
#include "entities/freeroam/FreeroamRules.h"

namespace coop::freeroam {

// the world's state as the host has it: here as the host last sent it (a partner), or ours (the host)
GlobalState& World();
// the host keeps the hour where it is (the menu's "stop the clock"): every game's clock waits
bool ClockPaused();

// The density multipliers of the game (CPopulation::PedDensityMultiplier, CCarCtrl::CarDensityMultiplier) as this
// player's menu scales them, each frame (Apply). PedBase / CarBase: the multiplier without our scale, as a mission set it
DensityScale& PedScale();
DensityScale& CarScale();
float PedBase(float current);
float CarBase(float current);

}  // namespace coop::freeroam
