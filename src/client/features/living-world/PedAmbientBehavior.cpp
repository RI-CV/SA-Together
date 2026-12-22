// What the random people near our player carry and do (PedAmbientBehavior.h).
#include "features/living-world/PedAmbientBehavior.h"

#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "common/api/protocol/Protocol.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/ped/Peds.h"
#include "features/living-world/AssetLoader.h"
#include "features/living-world/LivingSync.h"
#include "shared/api/net-session/Session.h"
#include "shared/game/Anim.h"
#include "shared/game/Game.h"
#include "shared/game/Script.h"
#include "shared/lib/memory/Memory.h"

namespace coop::living {

namespace {
using namespace game;
using game::script::Cmd;
static_assert(PROP_KINDS == sync::kNoProp, "G_PED_PROP's 'none' is AssetLoader's PROP_KINDS");

constexpr float kScanRange = 45.0f, kDropRange = 55.0f, kDangerRange = 40.0f;
constexpr int kRightHand = 24, kLeftHand = 34;  // RpHAnim bone ids (BONE_R_HAND, BONE_L_HAND), as CLEO+'s scripts name them
constexpr int kMaxCarry[] = {0, 6, 12, 20}, kMaxRoutines[] = {0, 1, 2, 4};
constexpr int kCarryChance[] = {0, 25, 40, 60};               // percent of the people looked at
constexpr uint64_t kRoutineGapMs[] = {0, 6000, 3000, 1500};  // at most one routine begins in this time

// How a prop hangs on the hand: the offsets and turns of the original's scripts (PedsWalk, PedsHomeless, PedsRain). The
// bags and cases are modelled in the hand's place (offset 0).
struct Hold {
    int bone;
    CVector off;
    CVector turnDeg;  // about the bone's x, then y, then z
    float scale;
    const char* walk;  // LIVING's walk played with it (TASK_PLAY_ANIM_SECONDARY), or none
    bool keepLast;     // the walk holds its last frame (the umbrella raised)
};
Hold HoldOf(Prop kind) {
    switch (kind) {
        case NEWSPAPER: return {kRightHand, {0.25f, 0.02f, 0}, {0, 0, -2.0f}, 0.85f, "Walk2", false};
        case COFFEE:
        case CUP:
        case BOTTLE: return {kRightHand, {0.09f, 0.025f, -0.02f}, {0, 0, 0}, 0.9f, nullptr, false};
        case CIGARETTE: return {kRightHand, {0.04f, 0.1f, 0.05f}, {0, 0, 0}, 1.0f, "WalkSmoke", false};
        case UMBRELLA: return {kRightHand, {0, 0, 0}, {0, 0, 0}, 1.0f, "RainRight", true};
        default: return {kRightHand, {0, 0, 0}, {0, 0, 0}, 1.0f, nullptr, false};  // cases, bags, toolboxes
    }
}

struct Carry {
    CPed* ped = nullptr;
    int handle = -1;
    bool plain = true;  // looked at: nothing for it
    Prop kind = PROP_KINDS;
    void* clump = nullptr;
    Hold hold{};
    // a routine: its animation in the game's block, when it began, whether its prop came with it
    const char* rAnim = nullptr;
    const char* rBlock = nullptr;
    uint64_t rStartMs = 0;
    bool rProp = false;
    uint32_t seed = 0;  // which model of its kind (PropClump): the copies draw the same one
    // what the other games were told of it (G_PED_PROP), under the net id it had then (0: not announced)
    uint16_t netId = 0;
    sync::PropWire sent;
    bool told = false;
    uint64_t toldMs = 0;
};
std::vector<Carry> g_carry;
std::set<int> g_nativeBlocks;  // the game's blocks we asked the streaming for
uint64_t g_lastRoutineMs = 0;
uint32_t g_rng = 0x9E3779B9u;

uint32_t Rand() {
    g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5;
    return g_rng;
}
bool Chance(int percent) { return (int)(Rand() % 100) < percent; }

uint32_t Key(const char* s) { return Call<0x53CF30, uint32_t>(s); }  // CKeyGen::GetUppercaseKey

// peds.ide's names, by the model info's key (CBaseModelInfo::m_nKey): a mod that moved the numbers keeps them
struct Names {
    std::vector<uint32_t> keys;
    explicit Names(std::initializer_list<const char*> list) {
        for (const char* n : list) keys.push_back(Key(n));
    }
    bool Has(uint32_t k) const {
        for (uint32_t x : keys)
            if (x == k) return true;
        return false;
    }
};
const Names& Suits() {  // STAT_SUIT_GUY / STAT_SUIT_GIRL in suits, and the rich in suits
    static Names n{"BMYBU", "WMYBU", "HMYRI", "WMOPREA", "WMORI",  "WMOMIB",  "BMYMIB", "SOMYRI",  "SOMYBU",
                   "SBMORI", "SOMOBU", "SWMORI", "SOFYBU", "BFYBU", "WFYBU", "VWFYCRP", "VBFYCRP"};
    return n;
}
const Names& Workers() {  // the building sites' and the garages' workers
    static Names n{"WMYCON", "WMYCONB", "BMYCON", "WMYMECH"};
    return n;
}
const Names& Sporty() {  // the beach's, the joggers, the skaters and the cyclists: never a bag or a newspaper
    static Names n{"BFYBE", "HFYBE", "WFYLG",  "BMYBE",  "HMYBE",  "WMYBE",   "WFYBE",  "WFYJG",
                   "WMYJG", "WMYLG", "WFYRO", "WMYRO", "WMYBMX", "BMYMOUN", "WMYMOUN"};
    return n;
}

uint32_t ModelKey(CPed* ped) {
    void* mi = ModelInfoOf(ped->ModelIndex());
    return mi ? Field<uint32_t>(mi, 0x04) : 0;  // CBaseModelInfo::m_nKey
}

int Hour() { return Ref<uint8_t>(0xB70153); }  // CClock::ms_nGameClockHours
bool Raining() {  // the weather now: LA's and the countryside's rain (8, 16), as the original's PedsRain
    int16_t w = Ref<float>(0xC8130C) < 0.5f ? Ref<int16_t>(0xC81320) : Ref<int16_t>(0xC8131C);  // CWeather: Old, New
    return w == 8 || w == 16;
}

bool Gang(CPed* p) {
    int t = p->PedType();
    return (t >= PED_TYPE_GANG1 && t <= PED_TYPE_GANG10) || t == PED_TYPE_DEALER || t == PED_TYPE_CRIMINAL;
}
bool Female(CPed* p) { return p->PedType() == PED_TYPE_CIVFEMALE || p->PedType() == PED_TYPE_PROSTITUTE; }

// no event response (CTaskManager: physical response, event response temp and non-temp): not hit, fleeing or fighting
bool Calm(CPed* p) {
    void* intel = p->Intelligence();
    if (!intel) return false;
    for (int i = 0; i < 3; ++i)
        if (Field<void*>(intel, 0x04 + i * 4)) return false;
    return true;
}

bool Same(const Carry& c) { return c.ped && IsPedValid(c.ped) && GetPedRef(c.ped) == c.handle; }

bool Eligible(CPed* p, CPed* me) {
    return p != me && p->CreatedBy() == PED_GAME && !p->IsPlayer() && p->Health() > 0.0f && !p->InVehicle() &&
           p->ActiveWeapon().type == 0 && p->AreaCode() == me->AreaCode() && p->MoveState() <= PEDMOVE_WALK && Calm(p) &&
           p->RwObject();
}

void* Playing(CPed* p, const char* name) {
    uint32_t k = Key(name);
    for (void* a = anim::First(p->RwObject()); a; a = anim::Next(a))
        if (anim::Hierarchy(a) && anim::NameKey(anim::Hierarchy(a)) == k && anim::BlendDelta(a) >= 0.0f) return a;
    return nullptr;
}
void FadeOut(CPed* p, const char* name) {
    if (void* a = name ? Playing(p, name) : nullptr) anim::FadeOut(a);
}

// The game's IFP in memory, asked for when not (GAME_REQUIRED, as Emotes asks: taken off again by
// SetModelIsDeletable, which leaves a mission script's MISSION_REQUIRED of the same block alone)
bool NativeBlockReady(const char* block) {
    int i = Call<0x4D3990, int>(block);  // CAnimManager::GetAnimationBlockIndex
    if (i < 0) return false;
    if (anim::BlockLoaded(i)) return true;
    if (g_nativeBlocks.insert(i).second) RequestModel(IfpBase() + i, 2);
    return false;
}

void StartWalk(Carry& c) {
    if (!c.hold.walk || !AnimsReady() || c.ped->MoveState() != PEDMOVE_WALK || Playing(c.ped, c.hold.walk)) return;
    // TASK_PLAY_ANIM_SECONDARY: ped, animation, block, blend, loop, lock X, lock Y, hold the last frame, time
    Cmd(0x0A1A).I(c.handle).S(c.hold.walk).S(kAnimBlock).F(4.0f).I(!c.hold.keepLast).I(0).I(0).I(c.hold.keepLast).I(-1).Run();
}

void Give(Carry& c, Prop kind) {
    uint32_t seed = Rand();
    void* clump = PropClump(kind, seed);
    if (!clump) return;
    c.plain = false;
    c.kind = kind;
    c.seed = seed;
    c.clump = clump;
    c.hold = HoldOf(kind);
    if ((kind == BRIEFCASE || kind == HANDBAG || kind == SHOPPING || kind == TOOLBOX) && Chance(50)) c.hold.bone = kLeftHand;
}

// the prop and its walk let go; the person stays (plain from now on, not looked at again while near)
void TakeAway(Carry& c, bool alive) {
    if (alive && Same(c)) {
        FadeOut(c.ped, c.hold.walk);
        FadeOut(c.ped, c.rAnim);
    }
    c.plain = true;
    c.kind = PROP_KINDS;
    c.clump = nullptr;
    c.hold = {};
    c.rAnim = c.rBlock = nullptr;
    c.rProp = false;
}

// still fits the hour (no shopping by night, cases in office hours) and the way it moves
bool StillFits(const Carry& c) {
    int h = Hour();
    switch (c.kind) {
        case SHOPPING:
        case NEWSPAPER: return h >= 8 && h < 20 && c.ped->MoveState() <= PEDMOVE_WALK;
        case BRIEFCASE:
        case HANDBAG:
        case COFFEE: return h >= 7 && h < 19;
        case UMBRELLA: return Raining();
        default: return true;
    }
}

// What the person gets (the original's errors put right: no shopping bags by night, no newspaper running or on the
// beach, nothing for a jogger, a skater or a swimmer)
void Decide(Carry& c, int level) {
    CPed* p = c.ped;
    uint32_t key = ModelKey(p);
    if (Sporty().Has(key) || !Chance(kCarryChance[level])) return;
    int h = Hour();
    bool night = h >= 20 || h < 4, gang = Gang(p), suit = Suits().Has(key), worker = Workers().Has(key);
    if (Raining() && !gang && !worker) return Give(c, UMBRELLA);
    if (suit && h >= 7 && h < 19) return Give(c, Chance(70) ? (Female(p) ? HANDBAG : BRIEFCASE) : COFFEE);
    if (worker) return Give(c, TOOLBOX);
    if (gang || night) return Give(c, Chance(50) ? CIGARETTE : BOTTLE);
    if (h >= 8 && h < 20 && (p->PedType() == PED_TYPE_CIVMALE || p->PedType() == PED_TYPE_CIVFEMALE))
        return Give(c, Chance(Female(p) ? 70 : 35) ? SHOPPING : (Chance(50) ? NEWSPAPER : CUP));
}

// a wall right behind (buildings and objects within 0.8 m): the smoke leaning on it, else standing
bool WallBehind(CPed* p) {
    CMatrix* m = p->Matrix();
    if (!m) return false;
    CVector from = m->pos, to = m->pos - m->forward * 0.8f;
    return !Call<0x56A490, bool>(&from, &to, true, false, false, true, false, false, false);  // CWorld::GetIsLineOfSightClear
}

// One routine, the game's own animations as its scripts play them (TASK_PLAY_ANIM): a look at the watch (COP_AMBIENT),
// a smoke (SMOKING, leaning on a wall when there is one) or, by night and among the gangs, a drink (BAR)
bool StartRoutine(Carry& c) {
    CPed* p = c.ped;
    if (p->MoveState() > PEDMOVE_WALK) return false;
    int h = Hour();
    bool night = h >= 20 || h < 4, rough = night || Gang(p), female = Female(p);
    const char *anim = nullptr, *block = nullptr;
    int ms = -1, bone = kRightHand;
    Prop with = PROP_KINDS;
    if (rough && Chance(50) && (c.plain || c.kind == CIGARETTE)) {
        bool lean = WallBehind(p);
        block = "SMOKING";
        anim = lean ? (female ? "F_smklean_loop" : "M_smklean_loop") : "M_smkstnd_loop";
        bone = female && lean ? kRightHand : kLeftHand;  // the hand each animation brings to the mouth (Emotes.cpp)
        with = CIGARETTE, ms = 8000 + (int)(Rand() % 6000);
    } else if (rough && (c.plain || c.kind == BOTTLE)) {
        block = "BAR", anim = female ? "dnk_stndF_loop" : "dnk_stndM_loop";
        with = BOTTLE, ms = 6000 + (int)(Rand() % 4000);
    } else if (!rough) {
        block = "COP_AMBIENT", anim = "Coplook_watch";  // once
    }
    if (!anim || !NativeBlockReady(block)) return false;
    if (with != PROP_KINDS && c.plain) {
        Give(c, with);
        if (c.plain) return false;
        c.rProp = true;
    }
    FadeOut(p, c.hold.walk);
    if (with != PROP_KINDS) c.hold.bone = bone, c.hold.walk = nullptr;
    // TASK_PLAY_ANIM: ped, animation, block, blend, loop, lock X, lock Y, hold the last frame, time (-1: once through)
    Cmd(0x0605).I(c.handle).S(anim).S(block).F(4.0f).I(ms > 0).I(0).I(0).I(0).I(ms).Run();
    c.rAnim = anim, c.rBlock = block, c.rStartMs = NowMs();
    return true;
}

// over by itself: the routine's prop goes with it; cut short (a hit, a danger, death): the prop stays in the hand
void EndRoutine(Carry& c, bool alive, bool cut) {
    if (alive && c.rAnim) FadeOut(c.ped, c.rAnim);
    bool prop = c.rProp;
    int bone = c.hold.bone;
    c.rAnim = c.rBlock = nullptr;
    c.rProp = false;
    if (prop && !cut) return TakeAway(c, alive);
    if (c.plain) return;
    c.hold = HoldOf(c.kind);  // what it carried before: back in its hand, its walk again at the next scan
    if (prop) c.hold.bone = bone;
}

// our player aims a gun near: every routine ends (the people take cover by themselves, the routines would hold them)
bool PlayerDanger(CPed* me) {
    int w = me->ActiveWeapon().type;
    return w >= 22 && w <= 38 && cam::WeaponMode() != 0;
}

// ----- the other games: what ours carry and do, told to them (G_PED_PROP). Only the people of ours Peds announced: one
// far from every other player stays this game's alone. Told on a change, and every 5 s while it carries something (a
// partner that restarted its game has the person again under the same number).
constexpr uint64_t kRetellMs = 5000;

uint8_t RoutineId(const char* anim) {
    for (uint8_t i = 1; anim && i < sync::kRoutineCount; ++i)
        if (!strcmp(anim, sync::kRoutineAnims[i].anim)) return i;
    return 0;
}

void Publish(Carry& c) {
    if (!Net().Online()) return;
    uint16_t id = 0;
    if (Same(c))
        if (NetPed* np = Peds::Instance().Find(c.ped); np && np->owner == Net().MyId()) id = np->netId;
    if (id != c.netId) c.netId = id, c.told = false;  // announced (again), or no more ours to tell
    if (!id) return;
    sync::PropWire now;
    now.netId = id;
    if (!c.plain && c.clump) {
        now.kind = c.kind, now.seed = c.seed;
        now.flags = (c.hold.bone == kLeftHand ? sync::PF_LEFT : 0) | (c.rProp ? sync::PF_ROUTINE_PROP : 0);
    }
    now.routine = RoutineId(c.rAnim);
    uint64_t t = NowMs();
    if (!c.told && now.Empty()) {  // a copy carries nothing until told
        c.sent = now, c.told = true;
        return;
    }
    if (c.told && now == c.sent && (now.Empty() || t - c.toldMs < kRetellMs)) return;
    Writer w(proto::G_PED_PROP);
    sync::WriteProp(w, now);
    Net().Send(proto::CH_RELIABLE, w);
    c.sent = now, c.told = true, c.toldMs = t;
}

// ----- the other games' people: what their owners say they carry, drawn on the copies here
struct Copy {
    sync::PropWire wire;
    uint64_t recvMs = 0;
    CPed* ped = nullptr;
    int handle = -1;
    bool everShown = false;  // its copy was made here
    void* clump = nullptr;
    Hold hold{};
};
std::map<uint16_t, Copy> g_copies;

bool CopyAlive(const Copy& c) { return c.ped && IsPedValid(c.ped) && GetPedRef(c.ped) == c.handle; }
void EndCopyRoutine(const Copy& c) {
    if (c.wire.routine && CopyAlive(c) && c.ped->Health() > 0.0f) FadeOut(c.ped, sync::kRoutineAnims[c.wire.routine].anim);
}

// ----- drawing: after the person, on its bone (CPed::Render runs with the person's lighting set)
using PedRenderFn = void(__fastcall*)(CPed*, void*);
PedRenderFn g_origPedRender = nullptr;
int g_drawn = 0;        // people with a prop: the hook looks only when there are any
int g_copiesDrawn = 0;  // the same of the copies

CVector TurnBy(CVector v, const CVector& deg) {
    constexpr float k = 3.14159265f / 180.0f;
    if (deg.x) {
        float c = std::cos(deg.x * k), s = std::sin(deg.x * k);
        v = {v.x, c * v.y - s * v.z, s * v.y + c * v.z};
    }
    if (deg.y) {
        float c = std::cos(deg.y * k), s = std::sin(deg.y * k);
        v = {c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
    }
    if (deg.z) {
        float c = std::cos(deg.z * k), s = std::sin(deg.z * k);
        v = {c * v.x - s * v.y, s * v.x + c * v.y, v.z};
    }
    return v;
}

void Draw(CPed* ped, void* prop, const Hold& hold) {
    auto* clump = (uint8_t*)ped->RwObject();
    if (!clump || clump[0] != 2 || ped->InVehicle()) return;  // rpCLUMP; on the ground and dead as well
    void* hier = Call<0x734A40, void*>(clump);  // GetAnimHierarchyFromSkinClump
    int i = hier ? Call<0x7C51A0, int>(hier, hold.bone) : -1;  // RpHAnimIDGetIndex
    auto* bones = hier ? Call<0x7C5120, uint8_t*>(hier) : nullptr;  // RpHAnimHierarchyGetMatrixArray: world matrices
    if (i < 0 || !bones) return;
    const CMatrix& b = *(const CMatrix*)(bones + (size_t)i * 0x40);
    auto axis = [&](const CVector& v) {
        CVector t = TurnBy(v, hold.turnDeg);
        return (b.right * t.x + b.forward * t.y + b.up * t.z) * hold.scale;
    };
    CMatrix m{};
    m.right = axis({1, 0, 0});
    m.forward = axis({0, 1, 0});
    m.up = axis({0, 0, 1});
    m.pos = b.pos + b.right * hold.off.x + b.forward * hold.off.y + b.up * hold.off.z;
    DrawClump(prop, m);
}

void __fastcall HookPedRender(CPed* ped, void* edx) {
    g_origPedRender(ped, edx);
    if (g_drawn)
        for (const Carry& c : g_carry)
            if (c.ped == ped && c.clump) {
                if (GetPedRef(ped) == c.handle) Draw(ped, c.clump, c.hold);
                return;
            }
    if (g_copiesDrawn)
        for (const auto& [id, c] : g_copies)
            if (c.ped == ped && c.clump) {
                if (GetPedRef(ped) == c.handle) Draw(ped, c.clump, c.hold);
                return;
            }
}

void Count() {
    g_drawn = 0;
    for (const Carry& c : g_carry) g_drawn += c.clump != nullptr;
}
void CountCopies() {
    g_copiesDrawn = 0;
    for (const auto& [id, c] : g_copies) g_copiesDrawn += c.clump && c.ped;
}

// G_PED_PROP: from the person's owner only (before its announcement here, from anyone: it comes in a moment)
void HandleProp(uint8_t from, Reader& r) {
    sync::PropWire p;
    if (!sync::ReadProp(r, p) || !sync::AcceptProp(Peds::Instance().OwnerOf(p.netId), from)) return;
    auto it = g_copies.find(p.netId);
    if (it != g_copies.end() && it->second.wire.routine != p.routine) EndCopyRoutine(it->second);
    if (p.Empty()) {
        if (it != g_copies.end()) g_copies.erase(it);
        return CountCopies();
    }
    Copy& c = g_copies[p.netId];
    if (c.wire.kind != p.kind || c.wire.seed != p.seed) c.clump = nullptr;  // looked up again (TickCopies)
    c.wire = p, c.recvMs = NowMs();
    if (p.kind != sync::kNoProp) {
        c.hold = HoldOf((Prop)p.kind);
        c.hold.walk = nullptr;  // its walk is its owner's animation: Peds' states bring it
        c.hold.bone = p.flags & sync::PF_LEFT ? kLeftHand : kRightHand;
    }
}

// a copy handed to this game (its owner gave it away or left): ours now, with what it carried (a routine's own prop
// goes with the routine: the routine is not carried on)
void Inherit(const Copy& c) {
    EndCopyRoutine(c);
    if (!sync::KeepsProp(c.wire)) return;
    void* clump = c.clump ? c.clump : PropClump((Prop)c.wire.kind, c.wire.seed);
    if (!clump) return;
    Carry* k = nullptr;
    for (Carry& x : g_carry)
        if (x.handle == c.handle) k = &x;
    if (!k) k = &g_carry.emplace_back();
    *k = Carry{};
    k->ped = c.ped, k->handle = c.handle, k->plain = false;
    k->kind = (Prop)c.wire.kind, k->seed = c.wire.seed, k->clump = clump;
    k->hold = HoldOf(k->kind);
    k->hold.bone = c.wire.flags & sync::PF_LEFT ? kLeftHand : kRightHand;
    LOGD("Living world: ped %d handed to us keeps its prop (kind %d)", c.handle, (int)k->kind);
}
}  // namespace

void InstallPedHooks() {
    mem::HookFn(0x5E7680, &HookPedRender, &g_origPedRender, "CPed::Render");
    Net().SetHandler(proto::G_PED_PROP, &HandleProp);
}

void TickCopies(bool livingOn) {
    if (g_copies.empty()) return;
    uint8_t myId = Net().MyId();
    uint64_t now = NowMs();
    for (auto it = g_copies.begin(); it != g_copies.end();) {
        Copy& c = it->second;
        uint8_t owner = Peds::Instance().OwnerOf(it->first);
        switch (sync::FateOf(owner, myId, CopyAlive(c), c.everShown, livingOn, sync::KeepsProp(c.wire), now - c.recvMs)) {
            case sync::CopyFate::KEEP: {  // its copy as it is now: made, made again or not yet
                int h = Peds::Instance().HandleOf(it->first);
                CPed* p = h >= 0 ? GetPed(h) : nullptr;
                c.ped = p, c.handle = p ? h : -1;
                c.everShown |= p != nullptr;
                if (!c.clump && c.wire.kind != sync::kNoProp) c.clump = PropClump((Prop)c.wire.kind, c.wire.seed);
                ++it;
                continue;
            }
            case sync::CopyFate::WAIT: ++it; continue;
            case sync::CopyFate::INHERIT: Inherit(c); break;
            case sync::CopyFate::CLEAR: EndCopyRoutine(c); break;
        }
        it = g_copies.erase(it);
    }
    CountCopies();
    Count();
}

bool CopiesWantAssets() {
    for (const auto& [id, c] : g_copies)
        if (c.wire.kind != sync::kNoProp && !c.clump) return true;
    return false;
}

void ForgetCopies() {
    g_copies.clear();
    g_copiesDrawn = 0;
}

void RetellPeds() {
    for (Carry& c : g_carry) c.told = false;
}

int CopiesNow() { return g_copiesDrawn; }

void ScanPeds(int level) {
    CPed* me = FindPlayerPed(0);
    CPoolHeader* pool = PedPool();
    if (!me || !pool || level < 1 || level > 3) return;
    CVector at = me->GetPosition();
    // the ones gone (out of the pool) or far: only then the prop leaves the hand, not with a push, a hit or death
    for (size_t i = 0; i < g_carry.size();) {
        Carry& c = g_carry[i];
        bool alive = Same(c);
        if (!alive || (c.ped->GetPosition() - at).Length() > kDropRange) {
            if (alive) TakeAway(c, c.ped->Health() > 0.0f), Publish(c);  // the copies let it go too
            g_carry.erase(g_carry.begin() + i);
            continue;
        }
        bool calm = c.ped->Health() > 0.0f && !c.ped->InVehicle() && Calm(c.ped);
        if (calm && !c.plain && !c.rAnim && !StillFits(c)) TakeAway(c, true);
        if (calm && !c.plain && !c.rAnim) StartWalk(c);
        ++i;
    }
    int carried = 0, routines = 0;
    for (const Carry& c : g_carry) carried += !c.plain, routines += c.rAnim != nullptr;
    // the new ones in range, each looked at once
    for (int i = 0; i < pool->size; ++i) {
        if (pool->byteMap[i] < 0) continue;
        auto* p = (CPed*)(pool->objects + (size_t)i * kPedPoolElemSize);
        if (!Eligible(p, me) || (p->GetPosition() - at).Length() > kScanRange) continue;
        int h = GetPedRef(p);
        bool known = false;
        for (const Carry& c : g_carry) known |= c.handle == h;
        if (known) continue;
        Carry& c = g_carry.emplace_back();
        c.ped = p, c.handle = h;
        if (carried < kMaxCarry[level]) {
            Decide(c, level);
            if (!c.plain) ++carried, StartWalk(c);
        }
    }
    // now and then a routine
    uint64_t now = NowMs();
    if (routines < kMaxRoutines[level] && now - g_lastRoutineMs >= kRoutineGapMs[level] && !g_carry.empty() &&
        !PlayerDanger(me)) {
        Carry& c = g_carry[Rand() % g_carry.size()];
        if (!c.rAnim && Same(c) && Eligible(c.ped, me) && (c.plain ? carried < kMaxCarry[level] : true) && StartRoutine(c))
            g_lastRoutineMs = now;
    }
    for (Carry& c : g_carry) Publish(c);
    Count();
}

void TickPeds() {
    if (g_carry.empty()) return;
    CPed* me = FindPlayerPed(0);
    bool danger = me && PlayerDanger(me);
    CVector at = me ? me->GetPosition() : CVector{};
    uint64_t now = NowMs();
    for (Carry& c : g_carry) {
        if (c.plain && !c.rAnim) continue;
        if (!Same(c)) {
            c.plain = true, c.clump = nullptr, c.rAnim = nullptr, c.rProp = false;
            continue;
        }
        CPed* p = c.ped;
        bool hurt = p->Health() <= 0.0f || p->InVehicle() || !Calm(p);
        // a routine: over when its animation is (after its blend in), at once on a danger
        if (c.rAnim) {
            bool near = danger && (p->GetPosition() - at).Length() < kDangerRange;
            if (hurt || near) EndRoutine(c, p->Health() > 0.0f, true);
            else if (now - c.rStartMs > 500 && !Playing(p, c.rAnim)) EndRoutine(c, true, false);
        }
        // the prop stays in the hand through a push, a hit, a flight and death: only its walk stops
        if (!c.plain && c.hold.walk && (hurt || p->MoveState() >= PEDMOVE_JOG)) {
            if (p->Health() > 0.0f) FadeOut(p, c.hold.walk);
            c.hold.walk = nullptr;
        }
    }
    for (Carry& c : g_carry) Publish(c);  // a routine over, a hand changed: the copies at once
    Count();
}

void DropAllPeds(bool alive) {
    for (Carry& c : g_carry)
        if (!c.plain || c.rAnim) {
            TakeAway(c, alive);
            if (alive) Publish(c);  // the copies let it go too (a world reset takes the people themselves)
        }
    g_carry.clear();
    g_drawn = 0;
}

void ReleaseNativeBlocks() {
    for (int i : g_nativeBlocks) Call<0x409C10>(IfpBase() + i);  // CStreaming::SetModelIsDeletable
    g_nativeBlocks.clear();
}

bool HoldProp(CPed* ped, Prop kind, bool leftHand) {
    if (!ped || !IsPedValid(ped)) return false;
    int h = GetPedRef(ped);
    Carry* c = nullptr;
    for (Carry& x : g_carry)
        if (x.handle == h) c = &x;
    if (!c) c = &g_carry.emplace_back(), c->ped = ped, c->handle = h;
    Give(*c, kind);
    if (c->plain) return false;
    c->hold.walk = nullptr;
    c->hold.bone = leftHand ? kLeftHand : kRightHand;
    Publish(*c);
    Count();
    return true;
}

void LetGo(CPed* ped) {
    for (size_t i = 0; i < g_carry.size(); ++i)
        if (g_carry[i].ped == ped) {
            g_carry[i].plain = true, g_carry[i].clump = nullptr;
            Publish(g_carry[i]);
            g_carry.erase(g_carry.begin() + i);
            break;
        }
    Count();
}

int CarriedNow() { return g_drawn; }
int RoutinesNow() {
    int n = 0;
    for (const Carry& c : g_carry) n += c.rAnim != nullptr;
    return n;
}

}  // namespace coop::living
