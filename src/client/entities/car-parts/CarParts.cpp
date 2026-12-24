// CVehicle::AddUpgrade (0x6DFA20) has CreateUpgradeAtomic (0x6D3510) make the part's atomic with a frame of its own, set
// that frame's matrix from the car model's UpgradePosnDesc of the part's kind (a position, a quaternion) and hang it on
// the car's frame; a part with a damaged shape gets a second atomic so. The place the game gives is worked out again from
// that same record each time, so nothing of a frame is remembered here: a part made anew (a repair, another part of its
// kind, a stored car) comes through the same function and is adjusted there.
#include "entities/car-parts/CarParts.h"

#include <algorithm>
#include <iterator>
#include <map>

#include "common/lib/log/Log.h"
#include "entities/freeroam/FreeroamRules.h"
#include "shared/lib/core/Core.h"
#include "shared/lib/memory/Memory.h"

namespace coop::carparts {

namespace {
using namespace game;

constexpr uint16_t kUpgradeAtomic = 0x800, kDamagedAtomic = 2;  // CVisibilityPlugins' atomic flags
constexpr uint16_t kReplaces = 0x100;                           // CBaseModelInfo flags of a part: takes the car's own's place

struct UpgradePosnDesc {  // CVehicleStructure::m_aUpgrades (+0xB4)
    float pos[3];
    float quat[4];
    int32_t frameId;  // -1: the car's model has no such place
};
static_assert(sizeof(UpgradePosnDesc) == 0x20);

struct RwMat {  // RwMatrix
    struct {
        float v[3];
        uint32_t flags;
    } row[4];  // right, up, at, pos; the first row's flags are the matrix's
};
static_assert(sizeof(RwMat) == 0x40);

std::map<int, Adjusted> g_adjusted;  // by the car's handle (a car that takes its place has another)
void DropGone() {
    std::erase_if(g_adjusted, [](const auto& car) { return !GetVehicle(car.first); });
}

int KindOf(int part) {  // the place of the car it goes on, -1 for a part that cannot be moved
    void* mi = ModelInfoOf(part);
    if (!mi) return -1;
    uint16_t flags = Field<uint16_t>(mi, 0x12);
    int kind = (flags >> 10) & 0x1F;
    return (flags & kReplaces) || kind >= 15 ? -1 : kind;
}

// the record AddUpgrade used for that atomic: a damaged shape hangs by the place after its own where the model names one
const UpgradePosnDesc* PlaceOf(CVehicle* v, int kind, bool damaged) {
    void* car = ModelInfoOf(v->ModelIndex());
    auto* structure = car ? Field<uint8_t*>(car, 0x5C) : nullptr;  // CVehicleModelInfo::m_pVehicleStruct
    if (!structure || kind < 0 || kind >= 18) return nullptr;
    auto* all = (const UpgradePosnDesc*)(structure + 0xB4);
    int other = !damaged ? -1 : kind <= 2 ? kind + 3 : kind == 6 || kind == 12 ? kind + 1 : -1;
    return other >= 0 && all[other].frameId != -1 ? &all[other] : &all[kind];
}

void Apply(void* atomic, const UpgradePosnDesc& place, const Adjust& a) {
    void* frame = Field<void*>(atomic, 0x04);
    if (!frame) return;
    RwMat own{};
    CallMethod<0x59C080>((void*)place.quat, &own);  // CQuaternion::Get(RwMatrix*), as the game does
    Pose p;
    for (int i = 0; i < 3; ++i) {
        std::copy_n(own.row[i].v, 3, p.axis[i]);
        p.pos[i] = place.pos[i];
    }
    p = Place(p, a);
    auto& m = Field<RwMat>(frame, 0x10);  // RwFrame::modelling
    for (int i = 0; i < 3; ++i) std::copy_n(p.axis[i], 3, m.row[i].v);
    std::copy_n(p.pos, 3, m.row[3].v);
    m.row[0].flags &= 0xFFFDFFFC;  // neither the identity nor orthonormal (0x7F18A0): the size is in it
    Call<0x7F0910>(frame);         // RwFrameUpdateObjects
}

const Adjust* Find(CVehicle* v, int part) {
    if (g_adjusted.empty()) return nullptr;
    auto car = g_adjusted.find(GetVehicleRef(v));
    if (car == g_adjusted.end()) return nullptr;
    auto it = car->second.find(freeroam::LeftHalfOf(part));
    return it == car->second.end() ? nullptr : &it->second;
}

Adjust ForHalf(const Adjust& a, int part) { return freeroam::LeftHalfOf(part) == part ? a : a.Mirrored(); }

struct Walk {
    CVehicle* v;
    int part;
    const Adjust* a;  // null: only counts
    int found;
};
void* __cdecl OnAtomic(void* atomic, void* data) {
    auto& w = *(Walk*)data;
    auto flags = Call<0x732370, uint16_t>(atomic);  // CVisibilityPlugins::GetAtomicId
    if (!(flags & kUpgradeAtomic)) return atomic;
    int model = Call<0x732250, int>(atomic);  // CVisibilityPlugins::GetModelInfoIndex
    if (freeroam::LeftHalfOf(model) != w.part) return atomic;
    const UpgradePosnDesc* place = PlaceOf(w.v, KindOf(model), (flags & kDamagedAtomic) != 0);
    if (!place) return atomic;
    ++w.found;
    if (w.a) Apply(atomic, *place, ForHalf(*w.a, model));
    return atomic;
}
int ForPart(CVehicle* v, int part, const Adjust* a) {  // its atomics on the car: both halves, both shapes
    void* clump = v ? v->RwObject() : nullptr;
    if (!clump || Field<uint8_t>(clump, 0) != 2 || KindOf(part) < 0) return 0;  // rpCLUMP
    Walk w{v, part, a, 0};
    Call<0x749B70>(clump, &OnAtomic, &w);  // RpClumpForAllAtomics
    return w.found;
}

using CreateUpgradeFn = void*(__fastcall*)(CVehicle*, void*, void*, const UpgradePosnDesc*, void*, bool);
CreateUpgradeFn g_origCreateUpgrade = nullptr;
void* __fastcall HookCreateUpgrade(CVehicle* v, void* edx, void* modelInfo, const UpgradePosnDesc* place, void* parent, bool damaged) {
    void* atomic = g_origCreateUpgrade(v, edx, modelInfo, place, parent, damaged);
    if (atomic && place && !g_adjusted.empty()) {
        int model = Call<0x732250, int>(atomic);
        if (const Adjust* a = Find(v, model)) Apply(atomic, *place, ForHalf(*a, model));
    }
    return atomic;
}

class CarParts : public Module {
public:
    const char* Name() const override { return "CarParts"; }
    void OnInstallHooks() override { mem::HookFn(0x6D3510, &HookCreateUpgrade, &g_origCreateUpgrade, "CVehicle::CreateUpgradeAtomic"); }
    void OnGameShutdown() override { g_adjusted.clear(); }  // the cars go with their world
} g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

bool Adjustable(CVehicle* v, int part) { return ForPart(v, freeroam::LeftHalfOf(part), nullptr) > 0; }

Adjust Get(CVehicle* v, int part) {
    const Adjust* a = v ? Find(v, part) : nullptr;
    return a ? *a : Adjust{};
}

int Outwards(CVehicle* v, int part) {
    part = freeroam::LeftHalfOf(part);
    bool pair = std::any_of(std::begin(freeroam::kLinkedParts), std::end(freeroam::kLinkedParts), [part](const auto& l) { return l[0] == part; });
    const UpgradePosnDesc* place = v && pair ? PlaceOf(v, KindOf(part), false) : nullptr;
    return !place ? 0 : place->pos[0] < 0.0f ? -1 : 1;
}

bool Set(CVehicle* v, int part, const Adjust& wanted) {
    part = freeroam::LeftHalfOf(part);
    Adjust a = wanted.Safe();
    if (!ForPart(v, part, &a)) return false;
    DropGone();
    if (a.None()) Forget(v, part);
    else g_adjusted[GetVehicleRef(v)][part] = a;
    return true;
}

void Forget(CVehicle* v, int part) {
    auto car = v ? g_adjusted.find(GetVehicleRef(v)) : g_adjusted.end();
    if (car == g_adjusted.end()) return;
    car->second.erase(freeroam::LeftHalfOf(part));
    if (car->second.empty()) g_adjusted.erase(car);
}

Adjusted AllOf(CVehicle* v) {
    if (g_adjusted.empty()) return {};
    auto car = g_adjusted.find(GetVehicleRef(v));
    if (car == g_adjusted.end()) return {};
    Adjusted all = car->second;
    int16_t on[kCarParts];
    std::copy_n((const int16_t*)v->Upgrades(), kCarParts, on);
    KeepOn(all, on);
    return all;
}

void Show(CVehicle* v, const Adjusted& all) {
    int h = GetVehicleRef(v);
    auto car = g_adjusted.find(h);
    Adjusted had = car == g_adjusted.end() ? Adjusted{} : car->second;
    if (had == all) return;
    DropGone();
    if (all.empty()) g_adjusted.erase(h);
    else g_adjusted[h] = all;
    const Adjust none;
    for (const auto& [part, a] : had)
        if (!all.count(part)) ForPart(v, part, &none);
    for (const auto& [part, a] : all)
        if (auto old = had.find(part); old == had.end() || !(old->second == a)) ForPart(v, part, &a);
}

}  // namespace coop::carparts
