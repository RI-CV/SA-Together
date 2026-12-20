#pragma once
// What the random people near our player carry and do (living_world 1-3). Every 400 ms the people of the game's own
// population (CPed::m_nCreatedBy random: never a mission's, never a copy of another game's person or a player) within
// 45 m, calm (no event response: not fighting, fleeing or hit), alive, on foot and unarmed, are each looked at once:
// by their model (peds.ide's names), their type, the hour and the rain they may get something in the hand, drawn on
// its bone after the person (a hook of CPed::Render) - not an object of the world, so no pool, no collision and nothing
// Props would send to the other players. Now and then one stops for a routine (a look at the watch, a smoke, a drink)
// played as the game's scripts play animations. A danger ends both at once; death, a car or 55 m take the prop away.
#include "features/living-world/AssetLoader.h"
#include "shared/game/Game.h"

namespace coop::living {

void InstallPedHooks();
// level 1-3. Scan: every 400 ms; Tick: each frame (dangers, the ones gone)
void ScanPeds(int level);
void TickPeds();
// everything let go: props gone, routines and walks faded out. alive: the people still exist (false on a world reset)
void DropAllPeds(bool alive);
void ReleaseNativeBlocks();  // the game's IFPs asked for the routines (SMOKING, BAR, COP_AMBIENT) made deletable again
int CarriedNow();            // people with a prop now
// A person of BarLife's gets a prop in the hand (a bottle, a cigarette), drawn as the passers-by's; LetGo takes it away.
// Its animations are BarLife's: no walk, no routine of ours.
bool HoldProp(game::CPed* ped, Prop kind, bool leftHand);
void LetGo(game::CPed* ped);
int RoutinesNow();

}  // namespace coop::living
