// A parachute for whoever gets into an aircraft, at its controls or as a passenger, or stands on one (features/aboard): each
// game gives its own player one, and the others see it as any weapon. It shares its place (slot 11) with the goggles,
// night vision and thermal: those our player carried are kept and come back once on the ground out of the aircraft,
// whether the parachute was used or not.
#include <algorithm>
#include <cmath>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/game/Game.h"
#include "shared/game/Script.h"
#include "shared/lib/core/Core.h"

namespace coop {

namespace {
using namespace game;
using game::script::Cmd;

constexpr int kParachute = 46, kSlot = 11;
constexpr int kNightVision = 44, kThermal = 45;

int g_goggles = 0, g_gogglesAmmo = 0;  // what the parachute took the place of
uint64_t g_lookMs = 0;

bool Aircraft(CVehicle* v) {
    if (!v || v->ModelIndex() == 539) return false;  // the Vortex: a hovercraft to its driver
    void* mi = ModelInfoOf(v->ModelIndex());
    switch (mi ? Field<int32_t>(mi, 0x3C) : -1) {  // CVehicleModelInfo::m_nVehicleType
        case VEHICLE_TYPE_HELI: case VEHICLE_TYPE_FHELI: case VEHICLE_TYPE_PLANE: case VEHICLE_TYPE_FPLANE: return true;
        default: return false;
    }
}

void Give(CPlayerPed* me, int type, int ammo) {
    int model = -1;
    Cmd(0x0781).I(type).Out(&model).Run();  // GET_WEAPONTYPE_MODEL
    if (model > 0) LoadModelNow(model);
    Cmd(0x01B2).I(GetPedRef(me)).I(type).I(ammo).Run();  // GIVE_WEAPON_TO_CHAR
}

class Parachute : public Module {
public:
    const char* Name() const override { return "Parachute"; }
    void OnGameStarted() override { g_goggles = g_gogglesAmmo = 0; }
    void OnPostProcess() override {
        if (!core::IsPlayerReady() || NowMs() - g_lookMs < 300) return;
        g_lookMs = NowMs();
        CPlayerPed* me = FindPlayerPed(0);
        if (me->Health() <= 0.0f || me->AreaCode() != 0) return;
        CWeapon& slot = me->Weapons()[kSlot];
        CVehicle* in = me->InVehicle() ? me->Vehicle() : nullptr;
        auto* on = (CVehicle*)me->AttachedTo();
        bool aboard = Aircraft(in) || (on && IsVehicleValid(on) && Aircraft(on));
        if (aboard) {
            if (slot.type == kParachute) return;
            if (slot.type == kNightVision || slot.type == kThermal) g_goggles = slot.type, g_gogglesAmmo = std::max(slot.ammoTotal, 1);
            Give(me, kParachute, 1);
            LOGI("Parachute: given in an aircraft%s", g_goggles ? " (the goggles kept for later)" : "");
            return;
        }
        // the goggles back on the ground, still or walking (not falling, not under the parachute)
        if (!g_goggles || in || on || std::fabs(me->MoveSpeed().z) > 0.05f) return;
        bool found = false;
        CVector p = me->GetPosition();
        float ground = Call<0x5696C0, float>(p.x, p.y, p.z, &found, (CEntity**)nullptr);  // CWorld::FindGroundZFor3DCoord
        if (!found || p.z - ground > 1.5f || (slot.type != kParachute && slot.type != 0)) return;
        Give(me, g_goggles, g_gogglesAmmo);
        LOGI("Parachute: the goggles (%d) back", g_goggles);
        g_goggles = g_gogglesAmmo = 0;
    }
};

Parachute g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

}  // namespace coop
