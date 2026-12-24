// The Freeroam mode's Mod Menu in the game (Freeroam.h). Each player's own actions are done in its game and reach the others
// as everything does there: its car's state and parts (entities/vehicle), its weapons and figures (its player's state,
// G_PLAYER_STATS), the cars it calls (the free spawner). The ramps are objects of every game: their owner says where
// (G_FREEROAM), each game makes its own copy and lets it go at its time. A heal or stars for another player are the host's,
// and only that player's game does them.
#include "features/freeroam/Freeroam.h"

#include <windows.h>
#undef GetObject  // GetObjectA: game::GetObject below

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "common/api/protocol/Protocol.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/car-dirt/CarDirt.h"
#include "entities/car-parts/CarParts.h"
#include "entities/freeroam/FreeroamState.h"
#include "entities/player/Players.h"
#include "entities/profile/Profile.h"
#include "entities/session/Flow.h"
#include "entities/vehicle/Vehicles.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/game/Script.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"

namespace coop::fr {

namespace {
using namespace game;
using game::script::Cmd;
using freeroam::RampAdd;
using freeroam::RampLedger;

constexpr int kModeFollowPed = 4, kModeCamOnAString = 18, kJumpCut = 2;  // CCamera's modes, a cut

bool Cutscene() { return Ref<uint8_t>(0xB5F851) || cam::WideScreenOn(); }
CPlayerPed* Me() { return core::IsPlayerReady() ? FindPlayerPed(0) : nullptr; }
bool InMode() { return Net().Online() && Net().Freeroam(); }
bool NeedMode(std::string& error) {
    if (InMode()) return true;
    error = TR("Режим Freeroam выключен: его включает хост.", "Freeroam mode is off: the host turns it on.");
    return false;
}
// our player may be moved and act: alive, free, no scene playing
bool Free(CPlayerPed* me, std::string& error) {
    if (!me || me->Health() <= 0.0f || Cutscene() || GetPad(0)->DisablePlayerControls || me->AttachedTo()) {
        error = TR("Сейчас этого сделать нельзя.", "You cannot do that right now.");
        return false;
    }
    return true;
}
CVehicle* Driven(CPlayerPed* me) {
    CVehicle* v = me && me->InVehicle() ? me->Vehicle() : nullptr;
    return v && v->Driver() == (CPed*)me ? v : nullptr;
}
float Ground(float x, float y, float z, bool& found) {
    found = false;
    return Call<0x5696C0, float>(x, y, z, &found, (CEntity**)nullptr);  // CWorld::FindGroundZFor3DCoord
}
void LoadPlace(CVector at) {
    Call<0x40ED80>(&at);                               // CStreaming::LoadSceneCollision
    Cmd(0x03CB).F(at.x).F(at.y).F(at.z).Run();         // LOAD_SCENE
}

// ---------------------------------------------------------------- ramps

std::map<uint8_t, RampLedger> g_ramps;      // by owner, ours too
std::map<uint8_t, RampAdd> g_ourRampSpots;  // ours by slot: told again to one who comes

void DeleteObjects(const std::vector<int>& handles) {
    for (int h : handles)
        if (h >= 0 && GetObject(h)) Cmd(0x0108).I(h).Run();  // DELETE_OBJECT
}

// the object of a ramp in this game, -1 when there is no room for it (the pool keeps its last slots for the game)
int MakeRamp(const RampAdd& a) {
    if (!HasRoom(ObjectPool(), kKeepObjects, "object") || !IsValidModel(a.model) || !LoadModelNow(a.model)) return -1;
    int h = -1;
    Cmd(0x029B).I(a.model).F(a.x).F(a.y).F(a.z).Out(&h).Run();  // CREATE_OBJECT_NO_OFFSET: where the owner put it
    if (h < 0 || !GetObject(h)) return -1;
    Cmd(0x0177).I(h).F(a.heading * 57.29578f).Run();  // SET_OBJECT_HEADING
    MarkModelNotNeeded(a.model);
    return h;
}

void SendRampDel(uint8_t slot) {
    Writer w(proto::G_FREEROAM);
    w.U8(freeroam::OP_RAMP_DEL);
    w.U8(slot);
    Net().Send(proto::CH_RELIABLE, w);
}

void ClearAll() {
    for (auto& [id, l] : g_ramps) DeleteObjects(l.Clear());
    g_ramps.clear();
    g_ourRampSpots.clear();
}

// ---------------------------------------------------------------- teleports

freeroam::SafeTracker g_safe;
freeroam::TeleportGuard g_guard;
int g_placeIndex = -1;

void PutAt(CPlayerPed* me, int8_t area, float x, float y, float z, float heading, const CVector& from) {
    int h = GetPedRef(me);
    LoadPlace({x, y, z});
    Cmd(0x04BB).I(area).Run();                   // SET_AREA_VISIBLE
    Cmd(0x0860).I(h).I(area).Run();              // SET_CHAR_AREA_VISIBLE
    Cmd(0x00A1).I(h).F(x).F(y).F(z - 1.0f).Run();  // SET_CHAR_COORDINATES: the feet a metre under the body's middle
    Cmd(0x0173).I(h).F(heading).Run();           // SET_CHAR_HEADING
    me->MoveSpeed() = {0, 0, 0};
    if (area) UseStreetDoor(area, {x, y, z}, from);  // the radar, a death inside, the shop's scripts as through its door
    LightArea(area, {x, y, z});
}

void StepTeleport(CPlayerPed* me) {
    if (!g_guard.Busy()) return;
    const freeroam::Place& to = g_guard.To();
    bool found = false;
    float ground = Ground(to.x, to.y, to.z + 1.5f, found);
    CVector at = me->GetPosition();
    switch (g_guard.Step(NowMs(), found, ground, at.z, me->AreaCode())) {
        case freeroam::TeleportGuard::Do::Place:
            PutAt(me, to.area, to.x, to.y, to.z, to.heading, at);
            LOGI("Freeroam: teleport to place %d (area %d, %.1f %.1f %.1f)", g_placeIndex, to.area, to.x, to.y, to.z);
            break;
        case freeroam::TeleportGuard::Do::Return: {
            const freeroam::SafeSpot& s = g_guard.From();
            PutAt(me, s.area, s.x, s.y, s.z, s.heading, at);
            ui::TheChat().AddError(TR("Там нет надёжной земли: вы вернулись на последнее безопасное место.",
                                      "There was no safe ground there: you are back at your last safe spot."));
            LOGW("Freeroam: place %d had no ground (found %d, %.1f, player at %.1f): back to %.1f %.1f %.1f area %d", g_placeIndex,
                 (int)found, ground, at.z, s.x, s.y, s.z, s.area);
            break;
        }
        case freeroam::TeleportGuard::Do::Finish: LOGI("Freeroam: teleport to place %d done", g_placeIndex); break;
        default: break;
    }
}

// ---------------------------------------------------------------- the camera

uint8_t g_spectating = 0xFF;
CVehicle* g_spectatedCar = nullptr;  // the vehicle the camera follows, null: the player on foot
bool g_spectatePointed = false;
bool g_freeCam = false, g_freeHud = false, g_hudWasHidden = false;
freeroam::FreeCam g_cam;
uint64_t g_camLastMs = 0;
bool g_menuKeys = false;  // the Mod Menu is open and takes the arrows

void RestoreCamera(bool restore) {
    if (restore && core::IsPlayerReady()) Cmd(0x02EB).Run();  // RESTORE_CAMERA_JUMPCUT
}

void EndSpectate(bool restore) {
    if (g_spectating == 0xFF) return;
    g_spectating = 0xFF, g_spectatedCar = nullptr, g_spectatePointed = false;
    RestoreCamera(restore);
}

void EndFreeCam(bool restore) {
    if (!g_freeCam) return;
    g_freeCam = false;
    RestoreCamera(restore);
    if (std::exchange(g_freeHud, false)) core::SetInterfaceHidden(g_hudWasHidden);  // as F7 had it
}

bool Held(int vk) { return GetAsyncKeyState(vk) < 0; }

void StepCamera(CPlayerPed* me) {
    // a scene takes the camera: it is the scene's, left to it (no restore over its own)
    if ((g_spectating != 0xFF || g_freeCam) && (Cutscene() || me->Health() <= 0.0f)) {
        bool scene = Cutscene();
        EndSpectate(!scene);
        EndFreeCam(!scene);
        return;
    }
    if (g_spectating != 0xFF) {
        const RemotePlayer* rp = Players::Instance().Get(g_spectating);
        CPed* ped = rp && rp->ped && IsPedValid(rp->ped) ? (CPed*)rp->ped : nullptr;
        float d = ped ? (ped->GetPosition() - me->GetPosition()).Length() : 1e9f;
        if (!freeroam::MaySpectate(ped != nullptr, d, ped && ped->AreaCode() == me->AreaCode(), false)) {
            ui::TheChat().AddSystem(TR("Камера вернулась к вам: игрок далеко или ушёл.", "The camera is yours again: the player is far or gone."));
            return EndSpectate(true);
        }
        CVehicle* car = ped->InVehicle() ? ped->Vehicle() : nullptr;
        if (!g_spectatePointed || car != g_spectatedCar) {
            if (car) Cmd(0x0158).I(GetVehicleRef(car)).I(kModeCamOnAString).I(kJumpCut).Run();  // POINT_CAMERA_AT_CAR
            else Cmd(0x0159).I(rp->pedHandle).I(kModeFollowPed).I(kJumpCut).Run();               // POINT_CAMERA_AT_CHAR
            g_spectatedCar = car, g_spectatePointed = true;
        }
    }
    if (g_freeCam) {
        uint64_t now = NowMs();
        float dt = std::min((now - g_camLastMs) / 1000.0f, 0.1f);
        g_camLastMs = now;
        bool keys = IsForeground() && !g_menuKeys;
        auto axis = [&](int plus, int minus) { return keys ? (Held(plus) ? 1.0f : 0.0f) - (Held(minus) ? 1.0f : 0.0f) : 0.0f; };
        CVector o = me->GetPosition();
        g_cam.Step(axis('W', 'S'), axis('D', 'A'), axis('E', 'Q'), axis(VK_LEFT, VK_RIGHT) * 1.6f * dt, axis(VK_UP, VK_DOWN) * 1.2f * dt, dt,
                   keys && Held(VK_SHIFT), o.x, o.y, o.z);
        float lx, ly, lz;
        g_cam.LookAt(lx, ly, lz);
        Cmd(0x015F).F(g_cam.x).F(g_cam.y).F(g_cam.z).F(0.0f).F(0.0f).F(0.0f).Run();  // SET_FIXED_CAMERA_POSITION
        Cmd(0x0160).F(lx).F(ly).F(lz).I(kJumpCut).Run();                              // POINT_CAMERA_AT_POINT
    }
}

// ---------------------------------------------------------------- the module

void Handle(uint8_t from, Reader& r) {
    uint8_t op = r.U8();
    if (!r.Ok() || from == Net().MyId()) return;
    if (op == freeroam::OP_RAMP_ADD) {
        RampAdd a;
        if (!a.Read(r) || !freeroam::AcceptRamp(from, Net().MyId()) || !InMode() || !core::IsPlayerReady() || !flow::InSharedWorld())
            return;
        RampLedger& theirs = g_ramps[from];
        // told again (its game had started over): the one standing here stays
        if (std::any_of(theirs.ramps.begin(), theirs.ramps.end(), [&](const RampLedger::Ramp& r) { return r.slot == a.slot && r.handle >= 0; }))
            return;
        std::vector<int> gone;
        int h = MakeRamp(a);
        theirs.Add(a.slot, h, NowMs(), a.lifeS * 1000u, gone);  // the cap holds for each owner here too
        DeleteObjects(gone);
        if (h < 0) LOGW("Freeroam: a ramp of player %d not made (no room or model %d)", from, a.model);
    } else if (op == freeroam::OP_RAMP_DEL) {
        uint8_t slot = r.U8();
        std::vector<int> gone;
        if (r.Ok() && g_ramps.count(from)) g_ramps[from].Remove(slot, gone), DeleteObjects(gone);
    } else if (op == freeroam::OP_RAMPS_GONE) {
        if (g_ramps.count(from)) DeleteObjects(g_ramps[from].Clear());
    } else if (op == freeroam::OP_HEAL || op == freeroam::OP_WANTED) {
        freeroam::Targeted t;
        CPlayerPed* me = Me();
        if (!t.Read(op, r) || !freeroam::AcceptTargeted(from, Net().HostId(), t.to, Net().MyId()) || !InMode() || !me) return;
        if (op == freeroam::OP_HEAL) {
            me->Health() = (float)PlayerInfos()[0].maxHealth;
            if (t.value) me->Armour() = (float)PlayerInfos()[0].maxArmour;
            ui::TheChat().AddSystem(TR("Хост вылечил вас.", "The host healed you."));
        } else {
            if (t.value == 0) Cmd(0x0110).I(0).Run();  // CLEAR_WANTED_LEVEL
            else Cmd(0x010D).I(0).I(t.value).Run();    // ALTER_WANTED_LEVEL
            ui::TheChat().AddSystem(Format(TR("Хост выставил вам розыск: %d.", "The host set your wanted level to %d."), t.value));
        }
        LOGI("Freeroam: op %d from the host applied (%d)", op, t.value);
    }
}

class Freeroam : public Module {
public:
    const char* Name() const override { return "Freeroam"; }

    void OnInstallHooks() override { Net().SetHandler(proto::G_FREEROAM, [](uint8_t from, Reader& r) { Handle(from, r); }); }

    void OnPeerResync(uint8_t id) override {
        // our ramps that still stand, to a game that started (one who came, or loaded again): its copies are gone there.
        // A game that has them already keeps its own; a life under the least is not worth one
        auto it = g_ramps.find(Net().MyId());
        if (it == g_ramps.end() || !InMode()) return;
        uint64_t now = NowMs();
        for (const RampLedger::Ramp& r : it->second.ramps) {
            auto spot = g_ourRampSpots.find(r.slot);
            uint64_t left = r.bornMs + r.lifeMs > now ? (r.bornMs + r.lifeMs - now) / 1000 : 0;
            if (spot == g_ourRampSpots.end() || left < (uint64_t)freeroam::kRampLifeMin) continue;
            RampAdd a = spot->second;
            a.lifeS = (uint16_t)left;
            Writer w(proto::G_FREEROAM);
            a.Write(w);
            Net().Send(proto::CH_RELIABLE, w);
        }
        (void)id;
    }
    void OnPeerLeave(uint8_t id) override {
        if (auto it = g_ramps.find(id); it != g_ramps.end()) DeleteObjects(it->second.Clear()), g_ramps.erase(it);
        if (g_spectating == id) EndSpectate(true);
    }
    void OnSessionEnd() override {
        ClearAll();
        EndSpectate(true);
        EndFreeCam(true);
        g_guard.Cancel();
        SetDensity(100, 100);
    }
    void OnGameShutdown() override {  // the world goes with its objects and its camera
        for (auto& [id, l] : g_ramps) l.Clear();
        g_ramps.clear();
        g_ourRampSpots.clear();
        g_spectating = 0xFF, g_freeCam = false, g_freeHud = false;
        g_guard.Cancel();
        freeroam::PedScale() = {}, freeroam::CarScale() = {};
    }

    void OnPreProcess() override {
        CPlayerPed* me = Me();
        if (!me) return;
        // our density on top of the game's, before the population runs
        float& peds = Ref<float>(0x8D2530);  // CPopulation::PedDensityMultiplier
        float& cars = Ref<float>(0x8A5B20);  // CCarCtrl::CarDensityMultiplier
        freeroam::PedScale().extra = (int)std::lround(Cfg().pedDensity * 100.0f);
        freeroam::CarScale().extra = (int)std::lround(Cfg().carDensity * 100.0f);
        for (auto [scale, value] : {std::pair{&freeroam::PedScale(), &peds}, std::pair{&freeroam::CarScale(), &cars}})
            if (scale->percent != 100 || scale->extra != 100 || scale->written >= 0.0f) *value = scale->Apply(*value);
        if (!InMode()) {  // the host turned the mode off: the camera ours, nothing of the menu's left
            EndSpectate(true);
            EndFreeCam(true);
            if (!g_ramps.empty()) ClearAll();
            g_guard.Cancel();
            return;
        }
        StepCamera(me);
    }

    void OnPostProcess() override {
        CPlayerPed* me = Me();
        if (!me) return;
        CVector p = me->GetPosition();
        bool water = (me->PhysicalFlags() & CPhysical::PF_SUBMERGED_IN_WATER) != 0;
        if (!g_guard.Busy())
            g_safe.Note(NowMs(), me->Health() > 0.0f, !me->IsInTheAir() && !water && !me->AttachedTo(), me->InVehicle(), p.x, p.y, p.z,
                        me->CurrentRotation() * 57.29578f, me->AreaCode());
        if (!InMode()) return;
        StepTeleport(me);
        for (auto& [id, l] : g_ramps) {
            std::vector<int> gone = l.Expire(NowMs());
            DeleteObjects(gone);
        }
        if (auto it = g_ramps.find(Net().MyId()); it != g_ramps.end())
            for (auto s = g_ourRampSpots.begin(); s != g_ourRampSpots.end();)
                s = std::any_of(it->second.ramps.begin(), it->second.ramps.end(), [&](const RampLedger::Ramp& r) { return r.slot == s->first; })
                        ? std::next(s)
                        : g_ourRampSpots.erase(s);
    }

    static void SetDensity(int peds, int cars) {
        freeroam::PedScale().percent = peds;
        freeroam::CarScale().percent = cars;
    }
};

Freeroam g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;

int Fitted(CVehicle* v, int group) {
    for (int s = 0; s < 15; ++s) {
        uint16_t m = v->Upgrades()[s];
        if (m != 0xFFFF && freeroam::GroupOf(m) == group) return m;
    }
    return -1;
}
}  // namespace

// ---------------------------------------------------------------- vehicles

bool Repair(std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    CVehicle* v = Driven(me);
    if (!v) return error = TR("Сядьте за руль.", "Get behind the wheel."), false;
    Cmd(0x0A30).I(GetVehicleRef(v)).Run();  // FIX_CAR: its damage goes to the others with its look
    v->Health() = 1000.0f;
    LOGI("Freeroam: vehicle %d repaired", (int)v->ModelIndex());
    return true;
}

bool Flip(std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    CVehicle* v = Driven(me);
    if (!v || v->IsTrain()) return error = TR("Сядьте за руль.", "Get behind the wheel."), false;
    int h = GetVehicleRef(v);
    CVector p = v->GetPosition();
    float heading = v->GetHeading() * 57.29578f;
    Cmd(0x00AB).I(h).F(p.x).F(p.y).F(p.z + 0.5f).Run();  // SET_CAR_COORDINATES: on its wheels
    Cmd(0x0175).I(h).F(heading).Run();                   // SET_CAR_HEADING: upright, the same way
    v->MoveSpeed() = {0, 0, 0}, v->TurnSpeed() = {0, 0, 0};
    return true;
}

bool Tunable(std::string& error, int* model) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me) return false;
    CVehicle* v = Driven(me);
    if (!v) return error = TR("Сядьте за руль машины.", "Get behind the wheel of a car."), false;
    if (model) *model = v->ModelIndex();
    if (v->VehicleSubClass() != freeroam::kVehicleAutomobile || freeroam::RemoteControlled(v->ModelIndex()))
        return error = TR("Детали ставятся только на машины (не мотоциклы, лодки, самолёты и игрушки).",
                          "Parts go on cars only (not bikes, boats, aircraft or toys)."),
               false;
    return true;
}

int FittedPart(int group) {
    CVehicle* v = Driven(Me());
    return v ? Fitted(v, group) : -1;
}

bool PartOn(int part) {
    CVehicle* v = Driven(Me());
    return v && part >= 0 && std::find(v->Upgrades(), v->Upgrades() + 15, (uint16_t)part) != v->Upgrades() + 15;
}

bool PartIsStandard(int part) {
    CVehicle* v = Driven(Me());
    return v && IsValidModel(part) && Call<0x49B010, bool>(part, v);  // CVehicleModelInfo::IsValidModForVehicle
}

bool FitPart(int part, std::string& error) {
    if (!Tunable(error)) return false;
    CVehicle* v = Driven(Me());
    if (!freeroam::PartAllowed(part, v->VehicleSubClass(), v->ModelIndex()) || !IsValidModel(part))
        return error = TR("Эта деталь не подходит.", "That part does not fit."), false;
    int h = GetVehicleRef(v);
    Cmd(0x06E9).I(part).Run();  // REQUEST_VEHICLE_MOD
    LoadAllRequestedModels();
    if (!Cmd(0x06EA).I(part).Run()) return error = TR("Деталь не загрузилась, попробуйте ещё раз.", "The part did not load, try again."), false;
    if (!PartHasPlace(v, part)) {
        // the car's model has no frame for it (app/patches leaves such a part off: the game would have crashed)
        LOGI("Freeroam: part %d has no place on car model %d", part, (int)v->ModelIndex());
        return error = TR("У этой машины нет места для этой детали: она не поставлена, чтобы игра не упала.",
                          "This car has no place for that part: it was left off so the game does not crash."),
               false;
    }
    std::vector<uint16_t> had(v->Upgrades(), v->Upgrades() + 15);
    int dummy = 0;
    Cmd(0x06E7).I(h).I(part).Out(&dummy).Run();  // ADD_VEHICLE_MOD
    if (!PartOn(part)) {  // its linked half has no place (app/patches), or the list of 15 is full
        LOGW("Freeroam: part %d did not go on car model %d", part, (int)v->ModelIndex());
        return error = TR("Деталь не встала на эту машину.", "The part did not go on this car."), false;
    }
    for (uint16_t old : had)  // the one it took the place of goes with its adjustment, as one taken off
        if (old != 0xFFFF && !PartOn(old)) carparts::Forget(v, old);
    LOGD("Freeroam: part %d on car model %d", part, (int)v->ModelIndex());
    return true;
}

bool RemovePart(int group, std::string& error) {
    if (!Tunable(error)) return false;
    CVehicle* v = Driven(Me());
    int part = Fitted(v, group);
    if (part < 0) return error = TR("Этой детали на машине нет.", "The car has no such part."), false;
    for (; part >= 0; part = Fitted(v, group)) {  // a group can hold parts of two kinds: a front and a back bullbar
        carparts::Forget(v, part);
        Cmd(0x06E8).I(GetVehicleRef(v)).I(part).Run();  // REMOVE_VEHICLE_MOD
        // nitro, hydraulics and the stereo stay on the list (RemoveVehicleUpgrade returns early for them): as Vehicles' copies
        for (int s = 0; s < 15; ++s)
            if (v->Upgrades()[s] == (uint16_t)part) v->Upgrades()[s] = 0xFFFF;
    }
    return true;
}

std::vector<int> AdjustableParts() {
    std::vector<int> parts;
    std::string error;
    if (!Tunable(error)) return parts;
    CVehicle* v = Driven(Me());
    for (int s = 0; s < 15; ++s)
        if (int part = v->Upgrades()[s]; part != 0xFFFF && freeroam::GroupOf(part) >= 0 && carparts::Adjustable(v, part)) parts.push_back(part);
    return parts;
}

carparts::Adjust PartAdjust(int part) { return carparts::Get(Driven(Me()), part); }
int PartOutwards(int part) { return carparts::Outwards(Driven(Me()), part); }

bool AdjustPart(int part, const carparts::Adjust& a, std::string& error) {
    if (!Tunable(error)) return false;
    if (!PartOn(part) || !carparts::Set(Driven(Me()), part, a))
        return error = TR("Этой детали на машине нет.", "The car has no such part."), false;
    return true;
}

int CarColour(int which) {
    CVehicle* v = Driven(Me());
    return v && which >= 0 && which < 2 ? v->Colors()[which] : -1;
}

bool SetCarColour(int which, int colour, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me) return false;
    CVehicle* v = Driven(me);
    if (!v || which < 0 || which > 1 || colour < 0 || colour >= freeroam::kCarColours)
        return error = TR("Сядьте за руль.", "Get behind the wheel."), false;
    int c[2] = {v->Colors()[0], v->Colors()[1]};
    c[which] = colour;
    Cmd(0x0229).I(GetVehicleRef(v)).I(c[0]).I(c[1]).Run();  // CHANGE_CAR_COLOUR
    return true;
}

int Paintjob() {
    CVehicle* v = Driven(Me());
    return v ? PaintjobOf(v) : -1;
}

bool SetPaintjob(int index, std::string& error) {
    if (!Tunable(error)) return false;
    if (index == -1) return TakePaintjobOff(Driven(Me())), true;
    if (index < 0 || index >= freeroam::kPaintjobs) return false;
    // CVehicle::SetRemap reads the model's paintjob at that index: a car without one stays as it is
    Cmd(0x06ED).I(GetVehicleRef(Driven(Me()))).I(index).Run();  // GIVE_VEHICLE_PAINTJOB
    return true;
}

int CarDirt() {
    CVehicle* v = Driven(Me());
    return v ? freeroam::DirtLevel(v->Dirt()) : 0;
}

bool DirtShows() { return cardirt::Shows(Driven(Me())); }

bool SetCarDirt(int level, std::string& error) {
    if (!Tunable(error)) return false;
    ShowDirt(Driven(Me()), std::clamp(level, 0, freeroam::kMaxDirt));
    return true;
}

// ---------------------------------------------------------------- ramps

bool Ramp(std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    if (me->AreaCode() != 0) return error = TR("Рампы ставятся только на улице.", "Ramps go outdoors only."), false;
    if (!flow::InSharedWorld()) return error = TR("Подождите, пока загрузится мир хоста.", "Wait for the host's world to load."), false;
    RampLedger& ours = g_ramps[Net().MyId()];
    int evicted = -1;
    uint32_t waitMs = 0;
    if (!ours.Admit(NowMs(), (uint32_t)std::clamp(Cfg().rampCooldown, freeroam::kRampCooldownMin, freeroam::kRampCooldownMax) * 1000u,
                    evicted, waitMs))
        return error = Format(TR("Следующая рампа через %.1f с.", "The next ramp in %.1f s."), waitMs / 1000.0f), false;
    CVehicle* v = me->InVehicle() ? me->Vehicle() : nullptr;
    CEntity* base = v ? (CEntity*)v : (CEntity*)me;
    CVector p = base->GetPosition();
    float speed = v ? v->MoveSpeed().Length() * 50.0f : 0.0f;  // per step of 1/50 s
    const freeroam::RampModel& m = freeroam::RampAt(Cfg().rampModel);
    freeroam::Spot s = freeroam::RampSpot(p.x, p.y, p.z, base->GetHeading(), speed, m);
    bool found = false;
    float z = Ground(s.x, s.y, p.z + 3.0f, found);
    s.z = (found && std::fabs(z - p.z) < 8.0f ? z : p.z - (v ? 0.5f : 1.0f)) - m.sink;
    RampAdd a;
    a.slot = ours.NextSlot();
    a.model = m.model;
    a.x = s.x, a.y = s.y, a.z = s.z, a.heading = s.heading;
    a.lifeS = (uint16_t)std::clamp(Cfg().rampLifetime, freeroam::kRampLifeMin, freeroam::kRampLifeMax);
    int h = MakeRamp(a);
    if (h < 0) return error = TR("Сейчас нет места для рампы: в игре слишком много объектов.", "No room for a ramp now: the game has too many objects."), false;
    std::vector<int> gone;
    if (evicted >= 0) {
        ours.Remove((uint8_t)evicted, gone);
        SendRampDel((uint8_t)evicted);
    }
    ours.Add(a.slot, h, NowMs(), a.lifeS * 1000u, gone);
    DeleteObjects(gone);
    g_ourRampSpots[a.slot] = a;
    Writer w(proto::G_FREEROAM);
    a.Write(w);
    Net().Send(proto::CH_RELIABLE, w);
    LOGI("Freeroam: ramp %d (model %d) at %.1f %.1f %.1f for %d s", a.slot, a.model, a.x, a.y, a.z, a.lifeS);
    return true;
}

void ClearOurRamps() {
    auto it = g_ramps.find(Net().MyId());
    if (it == g_ramps.end()) return;
    DeleteObjects(it->second.Clear());
    g_ourRampSpots.clear();
    Writer w(proto::G_FREEROAM);
    w.U8(freeroam::OP_RAMPS_GONE);
    Net().Send(proto::CH_RELIABLE, w);
}

int OurRamps() {
    auto it = g_ramps.find(Net().MyId());
    return it == g_ramps.end() ? 0 : (int)it->second.ramps.size();
}

// ---------------------------------------------------------------- teleports

bool GoToPlace(int index, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    if (index < 0 || index >= freeroam::kPlaceCount) return false;
    const freeroam::Place& to = freeroam::kPlaces[index];
    if (g_guard.Busy()) return error = TR("Перемещение уже идёт.", "A teleport is under way already."), false;
    if (me->InVehicle()) return error = TR("Сначала выйдите из транспорта.", "Get out of the vehicle first."), false;
    freeroam::SafeSpot from = g_safe.spot;
    if (!from.valid) {  // nothing noted yet: where we stand
        CVector p = me->GetPosition();
        from = {p.x, p.y, p.z, me->CurrentRotation() * 57.29578f, me->AreaCode(), true};
    }
    if (!g_guard.Start(from, to, NowMs())) return error = TR("Сюда переместиться нельзя.", "You cannot go there."), false;
    g_placeIndex = index;
    return true;
}

bool Teleporting() { return g_guard.Busy(); }

// ---------------------------------------------------------------- players

bool Heal(uint8_t who, bool armour, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me) return false;
    if (who == Net().MyId()) {
        me->Health() = (float)PlayerInfos()[0].maxHealth;
        if (armour) me->Armour() = (float)PlayerInfos()[0].maxArmour;
        return true;
    }
    if (!Net().IsHost()) return error = TR("Других игроков лечит только хост.", "Only the host heals other players."), false;
    if (!Net().Peers().count(who)) return false;
    Writer w(proto::G_FREEROAM);
    freeroam::Targeted{freeroam::OP_HEAL, who, (uint8_t)(armour ? 1 : 0)}.Write(w);
    Net().Send(proto::CH_RELIABLE, w);
    return true;
}

int Stars() {
    if (!Me()) return 0;
    int stars = 0;
    Cmd(0x01C0).I(0).Out(&stars).Run();  // STORE_WANTED_LEVEL
    return std::clamp(stars, 0, freeroam::kStars);
}

bool SetStars(uint8_t who, int stars, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me) return false;
    stars = std::clamp(stars, 0, freeroam::kStars);
    if (who == Net().MyId()) {
        if (stars == 0) Cmd(0x0110).I(0).Run();  // CLEAR_WANTED_LEVEL
        else Cmd(0x010D).I(0).I(stars).Run();    // ALTER_WANTED_LEVEL
        return true;
    }
    if (!Net().IsHost()) return error = TR("Розыск других игроков меняет только хост.", "Only the host changes other players' wanted level."), false;
    if (!Net().Peers().count(who)) return false;
    Writer w(proto::G_FREEROAM);
    freeroam::Targeted{freeroam::OP_WANTED, who, (uint8_t)stars}.Write(w);
    Net().Send(proto::CH_RELIABLE, w);
    return true;
}

bool Spectate(uint8_t who, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me) return false;
    if (Cutscene()) return error = TR("Сейчас идёт сцена.", "A scene is playing now."), false;
    const RemotePlayer* rp = Players::Instance().Get(who);
    CPed* ped = rp && rp->ped && IsPedValid(rp->ped) ? (CPed*)rp->ped : nullptr;
    float d = ped ? (ped->GetPosition() - me->GetPosition()).Length() : 1e9f;
    if (!freeroam::MaySpectate(ped != nullptr, d, ped && ped->AreaCode() == me->AreaCode(), false))
        return error = TR("Игрок слишком далеко: сначала переместитесь к нему.", "The player is too far: go over to them first."), false;
    EndFreeCam(false);
    g_spectating = who, g_spectatedCar = nullptr, g_spectatePointed = false;
    return true;
}

void StopSpectating() { EndSpectate(true); }
uint8_t Spectating() { return g_spectating; }

bool StartFreeCam(bool hideHud, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    EndSpectate(false);
    CVector at = cam::Source(), front = cam::Front();
    g_cam = {};
    g_cam.x = at.x, g_cam.y = at.y, g_cam.z = at.z;
    g_cam.heading = std::atan2(-front.x, front.y);
    g_cam.pitch = std::asin(std::clamp(front.z, -0.99f, 0.99f));
    g_camLastMs = NowMs();
    g_freeCam = true;
    if (hideHud) {  // F7's way: the game's HUD, the radar and ours not drawn; no script's flag touched
        g_hudWasHidden = core::InterfaceHidden();
        core::SetInterfaceHidden(true);
        g_freeHud = true;
    }
    return true;
}

void StopFreeCam() { EndFreeCam(true); }
bool FreeCamOn() { return g_freeCam; }
void MenuTakesKeys(bool open) { g_menuKeys = open; }
bool FreeCamKey(int vk) {
    if (!g_freeCam) return false;
    switch (vk) {
        case 'W': case 'A': case 'S': case 'D': case 'Q': case 'E': case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_SPACE: case VK_RETURN:
            return true;  // the camera's, not CJ's
    }
    return false;
}

// ---------------------------------------------------------------- figures and weapons

float StatValue(const freeroam::Stat& s) {
    if (!freeroam::StatIndexValid(s.id, s.integer)) return 0.0f;
    return s.integer ? (float)Ref<int32_t>(0xB79000 + (uintptr_t)(s.id - 120) * 4) : Ref<float>(0xB79380 + (uintptr_t)s.id * 4);
}

bool SetStat(const freeroam::Stat& s, float value, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me || !freeroam::StatIndexValid(s.id, s.integer)) return false;
    value = std::clamp(value, 0.0f, 1000.0f);
    if (s.integer) Ref<int32_t>(0xB79000 + (uintptr_t)(s.id - 120) * 4) = (int32_t)value;  // CStats::StatTypesInt
    else Ref<float>(0xB79380 + (uintptr_t)s.id * 4) = value;                              // CStats::StatTypesFloat
    // the body shows its fat and muscle once it is built again (as the gym does); not at the wheel, the game's rule
    if ((s.id == 21 || s.id == 23) && me->PedState() != 50) Call<0x5A82C0>(me, false);  // CClothes::RebuildPlayer
    if (Net().Online() && !Net().IsHost()) SaveProfileNow();  // the partner's skills are its profile's
    return true;
}

bool GiveWeapon(int type, int ammo, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    if (!freeroam::ValidWeapon(type) || !WeaponInTable(type)) return false;
    int model = -1;
    Cmd(0x0781).I(type).Out(&model).Run();  // GET_WEAPONTYPE_MODEL
    if (model > 0 && !LoadModelNow(model)) return error = TR("Оружие не загрузилось.", "The weapon did not load."), false;
    int h = GetPedRef(me);
    Cmd(0x01B2).I(h).I(type).I(freeroam::WholeWeapon(type) ? 1 : freeroam::SafeAmmo(ammo)).Run();  // GIVE_WEAPON_TO_CHAR
    if (model > 0) MarkModelNotNeeded(model);
    if (Net().Online() && !Net().IsHost()) SaveProfileNow();
    LOGI("Freeroam: weapon %d given (%d)", type, ammo);
    return true;
}

bool RemoveWeapon(int type, std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !me || !HasWeapon(type)) return false;
    Cmd(0x0555).I(GetPedRef(me)).I(type).Run();  // REMOVE_WEAPON_FROM_CHAR
    if (Net().Online() && !Net().IsHost()) SaveProfileNow();
    return true;
}

void RemoveAllWeapons() {
    CPlayerPed* me = Me();
    if (!me || !InMode()) return;
    Cmd(0x048F).I(GetPedRef(me)).Run();  // REMOVE_ALL_CHAR_WEAPONS
    if (Net().Online() && !Net().IsHost()) SaveProfileNow();
}

bool HasWeapon(int type, int* ammo) {
    CPlayerPed* me = Me();
    if (!me) return false;
    for (int s = 0; s < 13; ++s)
        if (me->Weapons()[s].type == type) {
            if (ammo) *ammo = me->Weapons()[s].ammoTotal;
            return true;
        }
    return false;
}

bool RefillWeapons(std::string& error) {
    CPlayerPed* me = Me();
    if (!NeedMode(error) || !Free(me, error)) return false;
    int h = GetPedRef(me), done = 0;
    for (int s = 0; s < 13; ++s) {
        int type = me->Weapons()[s].type;
        if (type <= 0 || freeroam::WholeWeapon(type)) continue;
        Cmd(0x017B).I(h).I(type).I(freeroam::kMaxAmmo).Run();  // SET_CHAR_AMMO
        ++done;
    }
    if (!done) return error = TR("У вас нет оружия с патронами.", "You have no weapon with rounds."), false;
    if (Net().Online() && !Net().IsHost()) SaveProfileNow();
    return true;
}

// ---------------------------------------------------------------- density

int PedPercent() { return freeroam::PedScale().percent; }
int CarPercent() { return freeroam::CarScale().percent; }
void SetPedPercent(int percent) { freeroam::PedScale().percent = std::clamp(percent, 0, 200); }
void SetCarPercent(int percent) { freeroam::CarScale().percent = std::clamp(percent, 0, 200); }

}  // namespace coop::fr
