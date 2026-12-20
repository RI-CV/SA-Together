#pragma once
// The urban fauna's common ground (RatSpawner, BirdSpawner). A rat or a bird is no entity of the game: no CObject, no
// CPed, nothing in a pool, so nothing Peds, Props or Vehicles could see or send. Each is a position, a heading and a
// frame of ours, drawn as a clump of AssetLoader right after the world (a hook of the call Idle makes to
// CVisibilityPlugins::RenderWeaponPedsForPC, after RenderScene), lit as the game lights its peds and objects. The
// ground under it is the world's collision (CWorld::FindGroundZFor3DCoord), what it fears is read each frame from the
// pools: our player, the other players' copies, people running and cars moving, a gun fired.
#include <cstdint>

#include "shared/game/Game.h"

namespace coop::living {

void InstallFaunaHooks();
// Each frame before the spawners: the threats near our player (within 60 m), the guns being fired
void ScanThreats(const game::CVector& player);
// a threat (our player, another player's copy, someone running, a car moving) within range of the point
bool ThreatWithin(const game::CVector& at, float range, game::CVector* nearest = nullptr);
bool ShotWithin(const game::CVector& at, float range);  // a gun fired this frame
bool PeopleWithin(const game::CVector& at, float range);  // anyone at all, still or not

bool OnCamera(const game::CVector& at, float radius);  // CCamera::IsSphereVisible
// The ground under the point (looked for from above it): false when there is none (the sea, the map's end)
bool GroundAt(const game::CVector& at, float above, float& z);
// nothing of the world between (buildings always; cars and objects when asked)
bool LineClear(const game::CVector& a, const game::CVector& b, bool vehicles, bool objects);

float StepSeconds();  // this frame's time (CTimer::ms_fTimeStep), 0 while the game is paused
uint32_t FaunaRand();
float FaunaRandF(float lo, float hi);

// Within a draw pass (the hook): one clump standing at pos, facing along dir (flat), scaled
void DrawCritter(void* clump, const game::CVector& pos, const game::CVector& dir, float scale);

}  // namespace coop::living
