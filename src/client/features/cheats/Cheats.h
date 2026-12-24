#pragma once
// The cheats of the Mod Menu (Freeroam mode, 2.1.0; Cheats.cpp). The global ones are the host's: it switches them and
// every game follows its state (G_CHEAT's 0xFF form), a partner sees them and changes nothing. The personal ones stay in
// the game where they are switched.

namespace coop::cheats {

bool Active(int id);  // CCheat::m_aCheatsActive
// host: a global cheat (freeroam::kGlobalCheats) on or off in every game; false for a partner or another cheat
bool SetGlobal(int id, bool on);
// host: the gravity (freeroam::kGravities) and the stopped clock, for every game
bool SetGravity(float gravity);
bool SetClockPaused(bool paused);
float Gravity();  // as it is now in this game
// our player's own: a toggle switches, a once-only one is given (freeroam::kPersonalToggles, kPersonalOnce)
bool ApplyPersonal(int id);

}  // namespace coop::cheats
