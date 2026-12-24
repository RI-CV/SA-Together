#pragma once
// The world's hour and weather (World.cpp): the host's, every game follows them (G_WORLD_STATE). The Mod Menu of the
// Freeroam mode sets them on the host; a partner's menu shows them.

namespace coop::world {

int Hour();
int Minute();
int Weather();  // the one forced, else the one coming
bool WeatherForced();
// host, Freeroam mode: false for a partner, out of range or offline
bool SetClock(int hour, int minute);
bool SetWeather(int weather);  // forced now, in every game
bool ReleaseWeather();         // the weather goes on by itself again

}  // namespace coop::world
