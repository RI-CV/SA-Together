#pragma once
// Flocks of birds on open ground (living_world 1-3; the models of Birds). Now and then, by day out of the rain, a flock
// of 3 to 5 lands on a spot 20 to 40 m from our player with open sky above and 5 m clear around (a square, a park, a
// pier: no roof, wall, tree or car near, nobody within 4 m, not on water), at most 4, 7 or 10 birds at once by level.
// They peck at the ground; our player, another player, someone running or a car moving within 9 m, or a gun fired
// within 40 m, puts the whole flock up: away from it, climbing steeply for 2 m (turning from what is in the way), then
// on a rising diagonal through whatever stands there, so none is ever caught. A flying bird goes out of sight or past
// 45 m. Local to this game (Fauna.h): no entity, nothing sent.
#include "shared/game/Game.h"

namespace coop::living {

void ScanBirds(const game::CVector& player, int level);  // every 500 ms
void TickBirds(const game::CVector& player);             // each frame, after ScanThreats
void DrawBirds();                                        // in Fauna's draw pass
void DropAllBirds();
int BirdsNow();

}  // namespace coop::living
