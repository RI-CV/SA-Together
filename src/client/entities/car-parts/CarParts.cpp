// CVehicle::AddUpgrade (0x6DFA20) has CreateUpgradeAtomic (0x6D3510) make the part's atomic with a frame of its own, set
// that frame's matrix from the car model's UpgradePosnDesc of the part's kind (a position, a quaternion) and hang it on
// the car's frame; a part with a damaged shape gets a second atomic so. The place the game gives is worked out again from
// that same record each time, so nothing of a frame is remembered here: a part made anew (a repair, another part of its
// kind, a stored car) comes through the same function and is adjusted there.
// A part that takes the place of the car's own (wheels, exhausts, bumpers) has no frame of its own: it is drawn on the
// car's (CVehicle::AddReplacementUpgrade 0x6D3830), which the game moves (a wheel each frame, a loose bumper). One that is
// adjusted gets a frame between them, as the game itself hangs the second pipe of a car with two (CreateReplacementAtomic
// 0x6D3700, its last parameter). Where the game looks for the part on the car's frame alone it is put back for that while.
#include "entities/car-parts/CarParts.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <vector>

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

int KindOf(int part, bool replaces = false) {  // the place of the car it goes on, -1 for one of the other sort
    void* mi = ModelInfoOf(part);
    if (!mi) return -1;
    uint16_t flags = Field<uint16_t>(mi, 0x12);
    int kind = (flags >> 10) & 0x1F;
    if (replaces) return (flags & kReplaces) ? kind : -1;  // the car's frame of that id (2 for the wheels: 5, 4 and 7 too)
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

Pose ReadPose(void* frame) {
    const auto& m = Field<RwMat>(frame, 0x10);  // RwFrame::modelling
    Pose p;
    for (int i = 0; i < 3; ++i) std::copy_n(m.row[i].v, 3, p.axis[i]);
    std::copy_n(m.row[3].v, 3, p.pos);
    return p;
}
void WritePose(void* frame, const Pose& p) {
    auto& m = Field<RwMat>(frame, 0x10);
    for (int i = 0; i < 3; ++i) std::copy_n(p.axis[i], 3, m.row[i].v);
    std::copy_n(p.pos, 3, m.row[3].v);
    m.row[0].flags &= 0xFFFDFFFC;  // neither the identity nor orthonormal (0x7F18A0): the size is in it
    Call<0x7F0910>(frame);         // RwFrameUpdateObjects
}

// the middle of what is drawn, from the part's origin
void Middle(void* atomic, float (&to)[3]) {
    void* geometry = Field<void*>(atomic, 0x18);
    if (void* shape = geometry ? Field<void*>(geometry, 0x5C) : nullptr) std::copy_n(&Field<float>(shape, 0x04), 3, to);  // RpMorphTarget's sphere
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
    float middle[3] = {0, 0, 0};
    Middle(atomic, middle);
    // a spoiler or a skirt grows from where it is fixed; one whose origin is the car's (a bullbar 3 m ahead of it), by itself
    if (std::hypot(middle[0], middle[1], middle[2]) < 1.0f) std::fill_n(middle, 3, 0.0f);
    WritePose(frame, Place(p, a, middle));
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

// ---- the parts that take the place of the car's own
constexpr int kWheels = 2, kWheelFrames[] = {2, 5, 4, 7};
constexpr int kNodes = 0x648;                                // CAutomobile::m_aCarNodes: the car's frames by id
constexpr uint32_t kOurs = 0x53504A41, kSecond = 0x53504A42;  // in a word of a frame's matrix RenderWare leaves alone

void* Clump(CVehicle* v) {
    void* clump = v ? v->RwObject() : nullptr;
    return clump && Field<uint8_t>(clump, 0) == 2 ? clump : nullptr;  // rpCLUMP
}
void*& FrameOf(void* atomic) { return Field<void*>(atomic, 0x04); }
void* ParentOf(void* frame) { return Field<void*>(frame, 0x04); }
uint32_t& Mark(void* frame) { return Field<RwMat>(frame, 0x10).row[1].flags; }
bool Between(void* frame) { return Call<0x732A20, int>(frame) == 0; }  // GetFrameHierarchyId: the car's own have one

struct Drawn {
    void *atomic, *frame, *car;  // the frame it is on, the car's: the same one until it is adjusted
    bool second;                 // the other pipe
};
std::vector<Drawn> Replacements(void* clump, int part) {  // -1: of any part
    struct Find {
        int part;
        std::vector<Drawn> all;
    } find{part, {}};
    auto each = [](void* atomic, void* data) -> void* {
        auto& f = *(Find*)data;
        int model = Call<0x732250, int>(atomic);
        void* frame = FrameOf(atomic);
        if (model < 0 || !frame || (f.part >= 0 && model != f.part) || (Call<0x732370, uint16_t>(atomic) & kUpgradeAtomic) ||
            KindOf(model, true) < 0)
            return atomic;
        bool between = Between(frame);
        if (void* car = between ? ParentOf(frame) : frame) f.all.push_back({atomic, frame, car, between && Mark(frame) == kSecond});
        return atomic;
    };
    using Each = void*(__cdecl*)(void*, void*);
    Call<0x749B70>(clump, (Each)each, &find);  // RpClumpForAllAtomics
    return find.all;
}

Pose InCar(void* frame, void* clump) {  // a frame of the car's in the car's axes
    Pose p = ReadPose(frame);
    for (void* f = ParentOf(frame); f && f != FrameOf(clump); f = ParentOf(f)) p = Within(p, ReadPose(f));
    return p;
}

// two pipes side by side; a car's exhaust may be twice in one place, in the middle, each drawing with both pipes
float SecondAt(void* car) { return ReadPose(car).pos[0] * Ref<float>(0x858B18); }  // as AddReplacementUpgrade puts the other
bool Paired(void* car) { return std::fabs(ReadPose(car).pos[0]) > 0.05f; }

void HangAt(CVehicle* v, void* frame, void* car, int kind, bool second, const Adjust& a, const float (&middle)[3]) {
    void* clump = Clump(v);
    if (kind != kWheels) {  // as the model has it: a loose bumper swings with its part
        void* mi = ModelInfoOf(v->ModelIndex());
        void* model = mi ? Field<void*>(mi, 0x1C) : nullptr;                                      // CBaseModelInfo::m_pRwObject
        if (void* rest = model ? Call<0x4C53C0, void*>(model, kind) : nullptr) car = rest, clump = model;  // GetFrameFromId
    }
    Pose own, base = InCar(car, clump), child;
    if (second) own.pos[0] = SecondAt(car);
    Pose at = Within(own, base);
    bool other = kind == kWheels ? at.pos[0] > 0.0f : second && Paired(car);
    if (ChildAt(Place(at, other ? a.Mirrored() : a, middle, kind == kWheels), base, child)) WritePose(frame, child);
}

void PutBack(const Drawn& d) {  // on the car's own frame, as the game has it
    if (d.second || d.frame == d.car) return;
    Call<0x74BF20>(d.atomic, d.car);  // RpAtomicSetFrame
    Call<0x7F05A0>(d.frame);          // RwFrameDestroy
}

int ForReplacement(CVehicle* v, int part, const Adjust* a) {
    int kind = KindOf(part, true);
    void* clump = Clump(v);
    if (!clump || kind < 0) return 0;
    std::vector<Drawn> all = Replacements(clump, part);
    float middle[3] = {0, 0, 0};  // of the whole shape, for the damaged one too; a wheel's origin is its middle
    for (const Drawn& d : all) {
        if (kind == kWheels || (Call<0x732370, uint16_t>(d.atomic) & kDamagedAtomic)) continue;
        Middle(d.atomic, middle);
        break;
    }
    for (Drawn& d : all) {
        if (!a) break;
        if (a->None() && !d.second) {
            PutBack(d);
            continue;
        }
        if (d.frame == d.car) {
            void* frame = Call<0x7F0410, void*>();  // RwFrameCreate
            if (!frame) continue;
            Call<0x732A00>(frame, 0);  // SetFrameHierarchyId: with none the game destroys it with its part (0x6D33B0)
            Mark(frame) = kOurs;
            Call<0x7F0B00>(d.car, frame);      // RwFrameAddChild
            Call<0x74BF20>(d.atomic, frame);
            d.frame = frame;
        }
        HangAt(v, d.frame, d.car, kind, d.second, *a, middle);
    }
    return (int)all.size();
}

int ForPart(CVehicle* v, int part, const Adjust* a) {  // its atomics on the car: both halves, both shapes
    void* clump = Clump(v);
    if (clump && KindOf(part, true) >= 0) return ForReplacement(v, part, a);
    if (!clump || KindOf(part) < 0) return 0;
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

// The game's own look at what is on one of the car's frames: what it has there itself, for as long as this lives
struct AsTheGameHasIt {
    CVehicle* v;
    int kind;
    AsTheGameHasIt(CVehicle* v, int node) : v(v), kind(std::find(std::begin(kWheelFrames), std::end(kWheelFrames), node) != std::end(kWheelFrames) ? kWheels : node) {
        if (void* clump = Clump(v))
            for (const Drawn& d : Replacements(clump, -1))
                if (KindOf(Call<0x732250, int>(d.atomic), true) == kind) PutBack(d);
    }
    ~AsTheGameHasIt() {
        auto car = g_adjusted.empty() ? g_adjusted.end() : g_adjusted.find(GetVehicleRef(v));
        if (car == g_adjusted.end()) return;
        for (const auto& [part, a] : car->second)
            if (KindOf(part, true) == kind) ForReplacement(v, part, &a);
    }
};

using CreateReplacementFn = void*(__fastcall*)(CVehicle*, void*, void*, void*, int, bool, bool);
CreateReplacementFn g_origCreateReplacement = nullptr;
void* __fastcall HookCreateReplacement(CVehicle* v, void* edx, void* modelInfo, void* frame, int id, bool damaged, bool ownFrame) {
    void* atomic = g_origCreateReplacement(v, edx, modelInfo, frame, id, damaged, ownFrame);
    if (atomic && ownFrame) Mark(FrameOf(atomic)) = kSecond;
    return atomic;
}
using AddReplacementFn = void(__fastcall*)(CVehicle*, void*, int, int);
AddReplacementFn g_origAddReplacement = nullptr;
void __fastcall HookAddReplacement(CVehicle* v, void* edx, int model, int node) {
    AsTheGameHasIt there(v, node);
    g_origAddReplacement(v, edx, model, node);
}
using RemoveReplacementFn = void(__fastcall*)(CVehicle*, void*, int);
RemoveReplacementFn g_origRemoveReplacement = nullptr;
void __fastcall HookRemoveReplacement(CVehicle* v, void* edx, int node) {
    AsTheGameHasIt there(v, node);
    g_origRemoveReplacement(v, edx, node);
}
using GetReplacementFn = int(__fastcall*)(CVehicle*, void*, int);
GetReplacementFn g_origGetReplacement = nullptr;
int __fastcall HookGetReplacement(CVehicle* v, void* edx, int node) {
    AsTheGameHasIt there(v, node);
    return g_origGetReplacement(v, edx, node);
}
using SpawnFlyingFn = void*(__fastcall*)(CVehicle*, void*, int, int);
SpawnFlyingFn g_origSpawnFlying = nullptr;
void* __fastcall HookSpawnFlying(CVehicle* v, void* edx, int node, int type) {  // a bumper falls off: the piece is made from it
    AsTheGameHasIt there(v, node);
    return g_origSpawnFlying(v, edx, node, type);
}

// A wheel's frame is written anew each frame, turned as it rolls and steers: its part is placed again from there, so that
// it stands off the car and leans the same way however far the wheel has rolled
using UpdateWheelFn = void(__fastcall*)(CVehicle*, void*, int, int);
UpdateWheelFn g_origUpdateWheel = nullptr;
void __fastcall HookUpdateWheel(CVehicle* v, void* edx, int node, int flags) {
    g_origUpdateWheel(v, edx, node, flags);
    if (g_adjusted.empty()) return;
    auto car = g_adjusted.find(GetVehicleRef(v));
    void* wheel = Field<void*>(v, kNodes + node * 4);
    if (car == g_adjusted.end() || !wheel || !Clump(v)) return;
    for (const auto& [part, a] : car->second) {
        if (KindOf(part, true) != kWheels) continue;
        for (void* f = Field<void*>(wheel, 0x98); f; f = Field<void*>(f, 0x9C))  // RwFrame::child, next
            if (Between(f) && Mark(f) == kOurs) HangAt(v, f, wheel, kWheels, false, a, {0, 0, 0});
    }
}

class CarParts : public Module {
public:
    const char* Name() const override { return "CarParts"; }
    void OnInstallHooks() override {
        mem::HookFn(0x6D3510, &HookCreateUpgrade, &g_origCreateUpgrade, "CVehicle::CreateUpgradeAtomic");
        mem::HookFn(0x6D3700, &HookCreateReplacement, &g_origCreateReplacement, "CVehicle::CreateReplacementAtomic");
        mem::HookFn(0x6D3830, &HookAddReplacement, &g_origAddReplacement, "CVehicle::AddReplacementUpgrade");
        mem::HookFn(0x6D39E0, &HookRemoveReplacement, &g_origRemoveReplacement, "CVehicle::RemoveReplacementUpgrade");
        mem::HookFn(0x6D3A50, &HookGetReplacement, &g_origGetReplacement, "CVehicle::GetReplacementUpgrade");
        mem::HookFn(0x6A8580, &HookSpawnFlying, &g_origSpawnFlying, "CAutomobile::SpawnFlyingComponent");
        mem::HookFn(0x6AA290, &HookUpdateWheel, &g_origUpdateWheel, "CAutomobile::UpdateWheelMatrix");
    }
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
    if (int kind = KindOf(part, true); kind >= 0) {
        if (kind == kWheels) return -1;
        if (void* clump = Clump(v))
            for (const Drawn& d : Replacements(clump, part))
                if (d.second && Paired(d.car)) return InCar(d.car, clump).pos[0] < 0.0f ? -1 : 1;
        return 0;
    }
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
