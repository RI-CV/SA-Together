// How far from the player the cars and the people appear (Experimental in F9).
//
// TheCamera + 0xF4 (CCamera::m_fGenerationDistMultiplier, 0xB6F11C) is what the game multiplies its creation and removal
// distances by: a car is made 160 m away (CCarCtrl::GenerateOneRandomCar, 0x430056) and the people by their own distances
// (CPopulation::PedCreationDistMultiplier, 0x6116C0, and the removal checks at 0x6120F7, 0x612120, 0x616776), the far cars
// are taken away past 170, 150 and 120 m, all times this value. It is back to 1 every frame (as the LOD one, which
// Project2DFX raises the same way), so it is scaled each frame after the camera made it: the creation and the removal move
// together, and nothing appears to be taken away at once. 0xB6F11C is read as well to fade the vehicles in the distance
// (0x732904): they fade further or nearer with it.
#include <algorithm>
#include <cmath>

#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"

namespace coop {

using namespace game;
using game::addr::TheCamera;

namespace {

class SpawnDistance : public Module {
public:
    const char* Name() const override { return "SpawnDistance"; }
    void OnPostProcess() override {
        if (!core::IsInGame()) return;
        float scale = Cfg().spawnDistance;
        if (!(scale >= 0.75f && scale <= 1.5f) || std::fabs(scale - 1.0f) < 0.005f) return;  // the game's own
        Ref<float>(TheCamera + 0xF4) *= scale;
    }
    static SpawnDistance& Instance() {
        static SpawnDistance m;
        return m;
    }
};

struct Reg {
    Reg() { core::RegisterModule(&SpawnDistance::Instance()); }
} g_reg;

}  // namespace

}  // namespace coop
