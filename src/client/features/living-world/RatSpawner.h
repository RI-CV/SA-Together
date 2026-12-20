#pragma once
// Rats by the rubbish (living_world 1-3; the model of Rats at the trash can). Every 500 ms the game's dumpsters and
// rubbish bags (objects 1227, 1235, 1264, 1265, 1343, 1344, 1345) within 35 m of our player, with nobody within 8 m,
// may each get 1 to 3 rats (more by level, three times likelier from 21 to 5 h), looked at again two minutes later.
// A rat walks around its dumpster on the ground, stopping now and then; our player, another player, someone running or
// a car moving within 7 m sends it running to the nearest wall away from them. It goes past 25 m or out of sight.
// Local to this game (Fauna.h): no entity, nothing sent.
#include "shared/game/Game.h"

namespace coop::living {

void ScanRats(const game::CVector& player, int level);  // every 500 ms
void TickRats(const game::CVector& player);             // each frame, after ScanThreats
void DrawRats();                                        // in Fauna's draw pass
void DropAllRats();
int RatsNow();

}  // namespace coop::living
