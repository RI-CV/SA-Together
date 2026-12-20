// The urban fauna's common ground (Fauna.h).
#include "features/living-world/Fauna.h"

#include <cstring>
#include <unordered_map>
#include <vector>

#include "features/living-world/AssetLoader.h"
#include "features/living-world/BirdSpawner.h"
#include "features/living-world/RatSpawner.h"
#include "shared/lib/memory/Memory.h"

namespace coop::living {

namespace {
using namespace game;

constexpr float kThreatScan = 60.0f;
constexpr float kRunning = 1.0f;  // m/s: a car moving faster than this is a threat (a parked one is not)

std::vector<CVector> g_threats, g_shots, g_people;
// each ped's gun and its rounds at the last scan: fewer of the same gun is a shot, even one whose firing state lasted
// less than a frame of ours
std::unordered_map<int, std::pair<int, int>> g_rounds, g_roundsNow;
uint32_t g_rng = 0x2545F491u;

// ----- drawing: right after the world (Idle -> CVisibilityPlugins::RenderWeaponPedsForPC, after RenderScene)
using RenderStateFn = int(__cdecl*)(int, void*);
RenderStateFn StateFn(int at) { return Field<RenderStateFn>(Ref<void*>(0xC97B24), at); }  // RwEngineInstance

// The states the clumps want, the frame's put back after: the depth tested and written, the textures' alpha blended
// (rwBLENDSRCALPHA, rwBLENDINVSRCALPHA), both faces (a wing is one plane). Fog and the rest stay the scene's.
struct DrawStates {
    // rwRENDERSTATEZTESTENABLE, ZWRITEENABLE, SRCBLEND, DESTBLEND, VERTEXALPHAENABLE, CULLMODE
    static constexpr int kWhich[] = {6, 8, 10, 11, 12, 20};
    static constexpr uintptr_t kOurs[] = {1, 1, 5, 6, 1, 1};
    static constexpr int kCount = sizeof(kWhich) / sizeof(kWhich[0]);
    uintptr_t was[kCount] = {};
    uint8_t directWas = 0;
    void* direct = nullptr;
    DrawStates() {
        for (int i = 0; i < kCount; ++i) StateFn(0x24)(kWhich[i], &was[i]), StateFn(0x20)(kWhich[i], (void*)kOurs[i]);
        // the lights a ped or an object of the street gets (CEntity::SetupLighting): the sun's directional on, the
        // frame's colours for peds, cars and objects at the brightness of an open street
        direct = Ref<void*>(0xC886EC);  // pDirect
        if (direct) directWas = Field<uint8_t>(direct, 0x02), Field<uint8_t>(direct, 0x02) = 1;  // rpLIGHTLIGHTATOMICS
        Call<0x735D90>(0.5f);  // SetLightColoursForPedsCarsAndObjects
    }
    ~DrawStates() {
        Call<0x735D30>();  // SetAmbientColours: the frame's own (CEntity::RemoveLighting)
        if (direct) Field<uint8_t>(direct, 0x02) = directWas;
        for (int i = 0; i < kCount; ++i) StateFn(0x20)(kWhich[i], (void*)was[i]);
    }
};

using WeaponPedsFn = void(__cdecl*)();
WeaponPedsFn g_origWeaponPeds = nullptr;
void __cdecl HookWeaponPeds() {
    if (RatsNow() + BirdsNow() > 0) {
        DrawStates states;
        DrawRats();
        DrawBirds();
    }
    g_origWeaponPeds();
}

bool Alive(CPed* p) { return p->Health() > 0.0f; }
}  // namespace

void InstallFaunaHooks() { mem::RedirectCallFn(0x53EAC4, &HookWeaponPeds, &g_origWeaponPeds); }

void ScanThreats(const CVector& player) {
    g_threats.clear(), g_shots.clear(), g_people.clear();
    g_threats.push_back(player);  // our player, on foot or in a car
    if (CPoolHeader* pool = PedPool()) {
        for (int i = 0; i < pool->size; ++i) {
            if (pool->byteMap[i] < 0) continue;
            auto* p = (CPed*)(pool->objects + (size_t)i * kPedPoolElemSize);
            CVector at = p->GetPosition();
            if ((at - player).Length() > kThreatScan || !Alive(p)) continue;
            int type = p->PedType();
            bool aPlayer = type == PED_TYPE_PLAYER1 || type == PED_TYPE_PLAYER2 || type == PED_TYPE_PLAYER_NETWORK;
            if (!aPlayer) g_people.push_back(at);
            if (aPlayer || p->MoveState() >= PEDMOVE_JOG) g_threats.push_back(at);
            const CWeapon& w = p->ActiveWeapon();
            if (w.type < 22 || w.type > 38) continue;  // the guns
            int h = GetPedRef(p), rounds = w.ammoInClip + w.ammoTotal;
            auto was = g_rounds.find(h);
            bool fewer = was != g_rounds.end() && was->second.first == w.type && rounds < was->second.second;
            if (w.state == 1 || fewer) g_shots.push_back(at);  // WEAPONSTATE_FIRING, or a round gone
            g_roundsNow[h] = {w.type, rounds};
        }
    }
    g_rounds.swap(g_roundsNow);
    g_roundsNow.clear();
    if (CPoolHeader* pool = VehiclePool()) {
        for (int i = 0; i < pool->size; ++i) {
            if (pool->byteMap[i] < 0) continue;
            auto* v = (CVehicle*)(pool->objects + (size_t)i * kVehiclePoolElemSize);
            CVector at = v->GetPosition();
            if ((at - player).Length() <= kThreatScan && v->MoveSpeed().Length() * 50.0f > kRunning) g_threats.push_back(at);
        }
    }
}

bool ThreatWithin(const CVector& at, float range, CVector* nearest) {
    float best = range;
    bool found = false;
    for (const CVector& t : g_threats)
        if (float d = (t - at).Length(); d < best) {
            best = d, found = true;
            if (nearest) *nearest = t;
        }
    return found;
}

bool ShotWithin(const CVector& at, float range) {
    for (const CVector& s : g_shots)
        if ((s - at).Length() < range) return true;
    return false;
}

bool PeopleWithin(const CVector& at, float range) {
    for (const CVector& p : g_people)
        if ((p - at).Length() < range) return true;
    return false;
}

bool OnCamera(const CVector& at, float radius) {
    return CallMethod<0x420D40, bool>((void*)addr::TheCamera, &at, radius);  // CCamera::IsSphereVisible
}

bool GroundAt(const CVector& at, float above, float& z) {
    bool found = false;
    z = Call<0x5696C0, float>(at.x, at.y, at.z + above, &found, (void*)nullptr);  // CWorld::FindGroundZFor3DCoord
    return found;
}

bool LineClear(const CVector& a, const CVector& b, bool vehicles, bool objects) {
    // CWorld::GetIsLineOfSightClear: buildings, vehicles, peds, objects, dummies, see-through, camera-ignore
    return Call<0x56A490, bool>(&a, &b, true, vehicles, false, objects, false, false, false);
}

float StepSeconds() { return TimeStep() / 50.0f; }

uint32_t FaunaRand() {
    g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5;
    return g_rng;
}
float FaunaRandF(float lo, float hi) { return lo + (hi - lo) * (float)(FaunaRand() % 10000) / 10000.0f; }

void DrawCritter(void* clump, const CVector& pos, const CVector& dir, float scale) {
    if (!clump) return;
    CVector f = CVector{dir.x, dir.y, 0}.Normalized();
    if (f.z > 0.5f) f = {0, 1, 0};  // no heading: Normalized's fallback
    CMatrix m{};
    m.forward = f * scale;
    m.right = CVector{f.y, -f.x, 0} * scale;  // right x forward = up
    m.up = CVector{0, 0, 1} * scale;
    m.pos = pos;
    DrawClump(clump, m);
}

}  // namespace coop::living
