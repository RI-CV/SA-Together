// Life at the bars (BarLife.h).
#include "features/living-world/BarLife.h"

#include <algorithm>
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
#include "entities/player/Players.h"
#include "entities/vehicle/Vehicles.h"
#include "features/living-world/AssetLoader.h"
#include "features/living-world/BarLocations.h"
#include "features/living-world/Fauna.h"
#include "features/living-world/LivingSync.h"
#include "features/living-world/PedAmbientBehavior.h"
#include "shared/api/net-session/Session.h"
#include "shared/game/Anim.h"
#include "shared/game/Script.h"

namespace coop::living {

namespace {
using namespace game;
using game::script::Cmd;

constexpr float kComeNear = 65.0f, kGoneFar = 80.0f, kRoomReach = 40.0f;
constexpr float kOutsideDanger = 40.0f, kAimNear = 25.0f, kRoomDanger = 35.0f;
constexpr float kSpawnClear = 3.5f;  // a parking spot: no car and no player within, or it waits for another time
constexpr int kCarsDay[] = {0, 2, 2, 3}, kCarsNight[] = {0, 2, 4, 5};
constexpr int kStreetDay[] = {0, 2, 4, 5}, kStreetNight[] = {0, 3, 5, 6};  // the street's people, six at most
constexpr int kRadioModel = 2226;  // LOW_HI_FI_3: a ghettoblaster (CJ_HI_FI2)
constexpr int kCueModel = 338, kCue = 7;  // the pool cue: its model (weapon.dat) and its weapon type
constexpr int kInside[] = {0, 4, 6, 8};
constexpr uint64_t kModelWaitMs = 10000;

enum class Role : uint8_t {
    CAR, RADIO,
    SMOKER, CHATTER, DRINKER, DRUNK_SIT, DRUNK_LEAN, RAPPER, DANCER, PISSER,  // the street's
    COUNTER, TABLE, SEAT, POOL, WATCH, BARTENDER,                              // the room's (DANCER too)
    HOSTILE                                                                    // after our player for a car taken
};

struct Local {
    int handle = -1;
    Role role = Role::CAR;
    bool female = false;
    const char* anim = nullptr;  // its loop
    const char* block = nullptr;
    uint64_t nextMs = 0;    // the counter's, the pool's and the bartender's now-and-then (an order, the chalk, a glass)
    bool inOnce = false;    // that one is playing, the loop comes back after it
    float health = 0;       // a car's as it was parked: less, our player hit it
    int weapon = -1;        // a hostile's, its model still coming: given once in
    uint64_t armMs = 0;     // by then with what it has (its fists)
    BarSpot spot{};         // the radio's: where it stands (told to the other games)
};

struct Scene {
    int bar = -1;
    bool room = false;
    bool built = false, panicked = false;
    bool angry = false;  // a parked car taken or hit: no more fleeing, some go for the player who took it
    uint64_t startMs = 0;
    std::vector<int> models;  // asked for the streaming
    std::vector<const char*> blocks;  // the game's IFPs its people play
    std::vector<Local> ents;
    int target = -1;  // the player the hostiles go for (ours or another's copy)
    uint8_t hour = 0, level = 0;  // what it was planned for: an heir makes the same
    // shared with the other games (2.0.4, LivingSync.h)
    bool shared = false;       // its people and cars announced as any (Peds, Vehicles), not kept local
    bool viewer = false;       // another game runs it: nothing made here but the radio, its people and cars are copies
    uint64_t claimMs = 0;      // claimed then (G_BAR_SCENE CLAIM): built once nobody else claimed it within kClaimSettleMs
    uint64_t notBeforeMs = 0;  // an heir builds after the old owner's copies are gone
    uint64_t toldMs = 0, wireMs = 0;
    uint8_t toldFlags = 0;
    size_t toldPeds = 0, toldCars = 0;
    bool panicTold = false, takeTold = false;  // a viewer told the owner once
};
Scene g_out, g_in;

// a room's spots, checked once per game run: the furniture's (each moved a little when something stands there), and
// in a room whose furniture says little more measured around its counter
struct RoomMeasured {
    const BarRoom* room = nullptr;
    bool done = false;
    uint64_t againMs = 0;  // nothing found (the room's collision not in yet, just after the door): tried again then
    int tries = 0;
    std::vector<RoomSpot> spots;
    bool bartender = false;
};
std::vector<RoomMeasured> g_rooms;
std::set<int> g_blocks;     // the game's IFPs we asked for
int g_lastBarOutside = -1;  // the bar whose door our player was last near: the room is its

uint32_t g_seed = 1;
uint32_t SeedRand() {
    g_seed ^= g_seed << 13, g_seed ^= g_seed >> 17, g_seed ^= g_seed << 5;
    return g_seed;
}

int Hour() { return Ref<uint8_t>(0xB70153); }
bool Evening() { return Hour() >= 18 || Hour() < 4; }

CVector Flat(const CVector& v) { return CVector{v.x, v.y, 0}.Normalized(); }
float HeadingOf(const CVector& dir) {  // SET_CHAR_HEADING's degrees: 0 north, 90 west
    float h = std::atan2(-dir.x, dir.y) * 180.0f / 3.14159265f;
    return h < 0 ? h + 360.0f : h;
}
CVector DirOf(float heading) {
    float a = heading * 3.14159265f / 180.0f;
    return {-std::sin(a), std::cos(a), 0};
}
float Turned(float heading, float by) { return std::fmod(heading + by + 360.0f, 360.0f); }
CVector At(const BarSpot& s) { return {s.x, s.y, s.z}; }

bool PlayerAiming(CPed* me) {
    int w = me->ActiveWeapon().type;
    return w >= 22 && w <= 38 && cam::WeaponMode() != 0;
}

bool BlockReady(const char* block) {
    if (!strcmp(block, "PED")) return true;
    int i = Call<0x4D3990, int>(block);  // CAnimManager::GetAnimationBlockIndex
    if (i < 0) return false;
    if (anim::BlockLoaded(i)) return true;
    if (g_blocks.insert(i).second) RequestModel(IfpBase() + i, 2);
    return false;
}

bool NoVehicleNear(const CVector& at, float range) {
    CPoolHeader* pool = VehiclePool();
    for (int i = 0; pool && i < pool->size; ++i) {
        if (pool->byteMap[i] < 0) continue;
        auto* v = (CVehicle*)(pool->objects + (size_t)i * kVehiclePoolElemSize);
        if ((v->GetPosition() - at).Length() < range) return false;
    }
    return true;
}
// a player of the game (ours or another's: their copies here are players too)
bool NoPlayerNear(const CVector& at, float range) {
    CPoolHeader* pool = PedPool();
    for (int i = 0; pool && i < pool->size; ++i) {
        if (pool->byteMap[i] < 0) continue;
        auto* p = (CPed*)(pool->objects + (size_t)i * kPedPoolElemSize);
        if (p->IsPlayer() && (p->GetPosition() - at).Length() < range) return false;
    }
    return true;
}

bool StandingClear(const CVector& g) {  // a person's room: nothing in the way from the knees to the head, nor around it
    if (!LineClear(g + CVector{0, 0, 0.3f}, g + CVector{0, 0, 1.8f}, true, true)) return false;
    CVector mid = g + CVector{0, 0, 1.0f};
    for (const CVector& d : {CVector{0.45f, 0, 0}, CVector{-0.45f, 0, 0}, CVector{0, 0.45f, 0}, CVector{0, -0.45f, 0}})
        if (!LineClear(mid, mid + d, true, true)) return false;
    return true;
}
bool WallBehind(const BarSpot& s) {  // something solid right behind the back: one leans on it
    CVector chest{s.x, s.y, s.z + 1.0f};
    return !LineClear(chest, chest - DirOf(s.heading) * 0.8f, true, true);
}

// ----- the measured spots, checked again right before each is used: the ground's height under it (the world's, not
// the table's), and for a car no car and no player within 3.5 m; for a person room to stand and nobody on it
bool CarSpotFree(const BarSpot& s, BarSpot& out) {
    float gz;
    if (!GroundAt(At(s), 2.0f, gz) || std::fabs(gz - s.z) > 1.0f) return false;
    CVector g{s.x, s.y, gz};
    if (!NoVehicleNear(g, kSpawnClear) || !NoPlayerNear(g, kSpawnClear)) return false;
    out = {s.x, s.y, gz, s.heading};
    return true;
}
bool PersonSpotFree(const BarSpot& s, BarSpot& out) {
    float gz;
    if (!GroundAt(At(s), 1.5f, gz) || std::fabs(gz - s.z) > 1.0f) return false;
    CVector g{s.x, s.y, gz};
    if (!StandingClear(g) || !NoPlayerNear(g, 1.5f) || !NoVehicleNear(g, 1.5f)) return false;
    out = {s.x, s.y, gz, s.heading};
    return true;
}

// a room's spots: the furniture's, each checked (and moved a little when something stands there); a room without them
// measured around its counter
RoomMeasured& MeasureRoom(const BarRoom* room) {
    for (RoomMeasured& r : g_rooms)
        if (r.room == room) return r;
    RoomMeasured& r = g_rooms.emplace_back();
    r.room = room;
    return r;
}
bool RoomSpotOk(const BarRoom& room, CVector p, BarSpot& out) {
    static const CVector kJitter[] = {{0, 0, 0},         {0.35f, 0, 0},       {-0.35f, 0, 0},       {0, 0.35f, 0},
                                      {0, -0.35f, 0},    {0.3f, 0.3f, 0},     {-0.3f, -0.3f, 0},    {0.3f, -0.3f, 0},
                                      {-0.3f, 0.3f, 0},  {0.7f, 0, 0},        {-0.7f, 0, 0},        {0, 0.7f, 0},
                                      {0, -0.7f, 0},     {0.5f, 0.5f, 0},     {-0.5f, -0.5f, 0},    {0.5f, -0.5f, 0},
                                      {-0.5f, 0.5f, 0}};
    for (const CVector& j : kJitter) {
        CVector q = p + j;
        float gz;
        if (!GroundAt({q.x, q.y, room.floorZ}, 1.2f, gz) || std::fabs(gz - room.floorZ) > 0.5f) continue;
        CVector g{q.x, q.y, gz};
        if (!LineClear(g + CVector{0, 0, 0.3f}, g + CVector{0, 0, 1.7f}, true, true)) continue;
        out.x = g.x, out.y = g.y, out.z = gz;
        return true;
    }
    return false;
}
// a chair: its seat stands where the person goes (no room to stand: right), only its floor under it is looked for
bool SeatOk(const BarRoom& room, const BarSpot& s) {
    float gz;
    return GroundAt({s.x, s.y, room.floorZ + 0.2f}, 1.2f, gz) && std::fabs(gz - room.floorZ) < 1.0f;
}
void MeasureRoomNow(RoomMeasured& r) {
    const BarRoom& room = *r.room;
    if (NowMs() < r.againMs) return;
    float floor;
    if (!GroundAt({room.bar.x, room.bar.y, room.floorZ}, 1.2f, floor)) {  // the floor not in yet
        r.againMs = NowMs() + 1000;
        return;
    }
    r.spots.clear();
    int dropped = 0;
    for (int i = 0; i < room.spotCount; ++i) {
        RoomSpot s = room.spots[i];
        bool ok = s.kind == SpotKind::SEAT ? SeatOk(room, s.at) : RoomSpotOk(room, At(s.at), s.at);
        if (ok) r.spots.push_back(s);
        else ++dropped, LOGD("Bar life: room %d, spot %d (kind %d) at %.2f %.2f left out: no room there", room.area, i, (int)s.kind, s.at.x, s.at.y);
    }
    if (room.measure) {
        // around the counter, within 7 m, seen from the entrance, room to stand, away from the furniture's spots: the
        // nearest to the counter first
        std::vector<std::pair<float, RoomSpot>> found;
        CVector eye = room.door + CVector{0, 0, 1.5f};
        for (float dx = -7.0f; dx <= 7.0f; dx += 1.0f)
            for (float dy = -7.0f; dy <= 7.0f; dy += 1.0f) {
                CVector p = room.bar + CVector{dx, dy, 0};
                float d = CVector{dx, dy, 0}.Length();
                if (d < 1.2f || d > 7.0f || (p - room.door).Length() < 2.5f) continue;
                float gz;
                if (!GroundAt({p.x, p.y, room.floorZ}, 1.2f, gz) || std::fabs(gz - room.floorZ) > 0.5f) continue;
                CVector g{p.x, p.y, gz};
                if (!StandingClear(g) || !LineClear(eye, g + CVector{0, 0, 1.5f}, false, true)) continue;
                CVector face = room.bar - g;
                found.push_back({d, {{g.x, g.y, gz, HeadingOf(Flat(face))}, d < 3.0f ? SpotKind::COUNTER : SpotKind::TABLE}});
            }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        size_t cap = r.spots.size() + 8;
        for (const auto& [d, s] : found) {
            bool near = false;
            for (const RoomSpot& t : r.spots) near |= (CVector{t.at.x - s.at.x, t.at.y - s.at.y, 0}).Length() < 1.3f;
            if (!near && r.spots.size() < cap) r.spots.push_back(s);
        }
    }
    BarSpot bt{};
    r.bartender = room.bartender && RoomSpotOk(room, At(*room.bartender), bt);
    r.done = true;
    if (r.spots.empty() && ++r.tries < 10) {  // the floor in, its furniture not yet: once a second, ten times at most
        r.done = false, r.againMs = NowMs() + 1000;
        return;
    }
    int kinds[6]{};
    for (const RoomSpot& s : r.spots) ++kinds[(int)s.kind];
    LOGI("Bar life: room %d measured: %zu spots (counter %d, table %d, seat %d, pool %d, watch %d, dance %d; %d of the "
         "furniture's left out), bartender %s", room.area, r.spots.size(), kinds[0], kinds[1], kinds[2], kinds[3], kinds[4],
         kinds[5], dropped, r.bartender ? "yes" : "no");
}

// ----- the entities
void Forget(Scene& s, bool alive) {
    for (const Local& e : s.ents) {
        if (!alive) continue;
        if (e.role == Role::RADIO) {
            if (Cmd(0x03CA).I(e.handle).Run()) Cmd(0x0108).I(e.handle).Run();  // DOES_OBJECT_EXIST, DELETE_OBJECT
        } else if (e.role == Role::CAR) {
            if (!Cmd(0x056E).I(e.handle).Run()) continue;  // DOES_VEHICLE_EXIST
            CVehicle* v = GetVehicle(e.handle);
            if (v && v->Driver()) Cmd(0x01C3).I(e.handle).Run();  // MARK_CAR_AS_NO_LONGER_NEEDED: someone drives it off
            else Cmd(0x00A6).I(e.handle).Run();                     // DELETE_CAR
        } else {
            if (!Cmd(0x056D).I(e.handle).Run()) continue;  // DOES_CHAR_EXIST
            if (CPed* p = GetPed(e.handle)) LetGo(p);
            Cmd(0x009B).I(e.handle).Run();  // DELETE_CHAR (the cue it holds goes with it)
        }
    }
    for (int m : s.models) Call<0x409C10>(m);  // CStreaming::SetModelIsDeletable
    s = Scene{};
}

void Play(Local& e, const char* anim, const char* block, bool loop) {
    if (!anim || !BlockReady(block)) return;
    // TASK_PLAY_ANIM: ped, animation, block, blend, loop, lock X, lock Y, hold the last frame, time (-1: as long as it is)
    Cmd(0x0605).I(e.handle).S(anim).S(block).F(4.0f).I(loop).I(0).I(0).I(0).I(-1).Run();
}

bool Chance(int pct) { return (int)(SeedRand() % 100) < pct; }
template <size_t N> const char* OneOf(const char* const (&list)[N]) { return list[SeedRand() % N]; }

// the game's IFPs a role plays
void BlocksOf(Role role, std::vector<const char*>& out) {
    auto add = [&](const char* b) {
        for (const char* h : out)
            if (!strcmp(h, b)) return;
        out.push_back(b);
    };
    switch (role) {
        case Role::SMOKER: add("SMOKING"); break;
        case Role::DRUNK_SIT: add("CRACK"), add("BEACH"); break;
        case Role::DRUNK_LEAN: add("SMOKING"), add("BAR"); break;
        case Role::RAPPER: add("RAPPING"); break;
        case Role::DANCER: add("DANCING"); break;
        case Role::PISSER: add("PAULNMAC"); break;
        case Role::SEAT: add("INT_OFFICE"); break;
        case Role::POOL: add("POOL"); break;
        case Role::DRINKER: case Role::COUNTER: case Role::TABLE: case Role::WATCH: case Role::BARTENDER: add("BAR"); break;
        default: break;
    }
}

const char* RoleName(Role r) {
    static const char* const kNames[] = {"car", "radio", "smoker", "chatter", "drinker", "drunk on the ground", "drunk leaning",
                                         "rapper", "dancer", "pisser", "counter", "table", "seated", "pool", "watching", "bartender",
                                         "hostile"};
    return kNames[(int)r];
}

bool SpawnPed(Scene& s, int model, const BarSpot& at, Role role, int area, bool rural = false) {
    if (!HasRoom(PedPool(), kKeepPeds, "bar life")) return false;
    bool female = model < 0;
    int m = female ? -model : model, h = -1;
    Cmd(0x009A).I(female ? PED_TYPE_CIVFEMALE : PED_TYPE_CIVMALE).I(m).F(at.x).F(at.y).F(at.z).Out(&h).Run();  // CREATE_CHAR
    CPed* p = h >= 0 ? GetPed(h) : nullptr;
    if (!p) return false;
    if (!s.shared) Peds::Instance().MarkLocal(p, false);  // never announced: this game's own (shared: the others' copies)
    Cmd(0x0173).I(h).F(at.heading).Run();  // SET_CHAR_HEADING
    Cmd(0x0638).I(h).I(1).Run();           // SET_CHAR_STAY_IN_SAME_PLACE (0x0337 is SET_CHAR_VISIBLE)
    if (area) Cmd(0x0860).I(h).I(area).Run();  // SET_CHAR_AREA_VISIBLE
    Local e;
    e.handle = h, e.role = role, e.female = female;
    e.nextMs = NowMs() + 4000 + SeedRand() % 12000;
    switch (role) {
        case Role::SMOKER: {
            bool lean = WallBehind(at);
            e.block = "SMOKING", e.anim = lean ? (female ? "F_smklean_loop" : "M_smklean_loop") : "M_smkstnd_loop";
            HoldProp(p, CIGARETTE, !(female && lean));  // the hand each brings to the mouth (as the routines')
            break;
        }
        case Role::CHATTER: e.block = "PED", e.anim = "IDLE_chat"; break;
        case Role::DRINKER:
        case Role::TABLE:
        case Role::WATCH:
            e.block = "BAR", e.anim = female ? "dnk_stndF_loop" : "dnk_stndM_loop";
            HoldProp(p, BOTTLE, false);
            break;
        case Role::DRUNK_SIT: {  // on the ground against the wall, a bottle in the hand
            static const char* const kCrack[] = {"crckidle1", "crckidle2", "crckidle3", "crckidle4"};
            if (Chance(60)) e.block = "CRACK", e.anim = OneOf(kCrack);
            else e.block = "BEACH", e.anim = "SitnWait_loop_W";
            HoldProp(p, BOTTLE, false);
            break;
        }
        case Role::DRUNK_LEAN:  // against the front, the bottle brought to the mouth now and then; no wall: swaying on its feet
            if (WallBehind(at)) e.block = "SMOKING", e.anim = female ? "F_smklean_loop" : "M_smklean_loop";
            else e.block = "BAR", e.anim = female ? "dnk_stndF_loop" : "dnk_stndM_loop";
            HoldProp(p, BOTTLE, false);
            break;
        case Role::RAPPER: {
            static const char* const kRap[] = {"RAP_A_Loop", "RAP_B_Loop", "RAP_C_Loop"};
            e.block = "RAPPING", e.anim = OneOf(kRap);
            break;
        }
        case Role::DANCER: {
            static const char* const kDances[] = {"dnce_M_a", "dnce_M_b", "dnce_M_c", "dnce_M_d", "dnce_M_e"};
            static const char* const kSoft[] = {"bd_clap", "dnce_M_a"};  // the street's: clapping, a step to the beat
            e.block = "DANCING", e.anim = s.room ? OneOf(kDances) : OneOf(kSoft);
            break;
        }
        case Role::PISSER: e.block = "PAULNMAC", e.anim = "Piss_loop"; break;
        case Role::COUNTER:  // ordering now and then, or leaning on it with a bottle (more of those in the country)
            if (Chance(rural ? 35 : 65)) {
                e.block = "BAR", e.anim = "Barcustom_loop";
            } else {
                e.block = "BAR", e.anim = female ? "dnk_stndF_loop" : "dnk_stndM_loop";
                HoldProp(p, BOTTLE, false);
            }
            break;
        case Role::SEAT: {
            // on the chair: no collision (its seat stands where the person is), held still
            Cmd(0x0619).I(h).I(0).Run();  // SET_CHAR_COLLISION off
            Cmd(0x04D7).I(h).I(1).Run();  // FREEZE_CHAR_POSITION
            static const char* const kSit[] = {"OFF_Sit_Idle_Loop", "OFF_Sit_Bored_Loop", "OFF_Sit_Drink"};
            e.block = "INT_OFFICE", e.anim = OneOf(kSit);
            if (!strcmp(e.anim, "OFF_Sit_Drink")) HoldProp(p, BOTTLE, false);
            break;
        }
        case Role::POOL:
            if (IsModelLoaded(kCueModel)) Cmd(0x01B2).I(h).I(kCue).I(1).Run();  // GIVE_WEAPON_TO_CHAR: the cue
            e.block = "POOL", e.anim = "POOL_Idle_Stance";
            break;
        case Role::BARTENDER: e.block = "BAR", e.anim = "BARman_idle"; break;
        default: break;
    }
    Play(e, e.anim, e.block, true);
    s.ents.push_back(e);
    return true;
}

bool SpawnCar(Scene& s, int model, const BarSpot& at) {
    if (!HasRoom(VehiclePool(), kKeepVehicles, "bar life")) return false;
    int h = -1;
    Cmd(0x00A5).I(model).F(at.x).F(at.y).F(at.z).Out(&h).Run();  // CREATE_CAR
    CVehicle* v = h >= 0 ? GetVehicle(h) : nullptr;
    if (!v) return false;
    if (!s.shared) Vehicles::Instance().KeepLocal(v);  // not announced while nobody drives it (shared: as any car)
    Cmd(0x0175).I(h).F(at.heading).Run();  // SET_CAR_HEADING
    Cmd(0x020A).I(h).I(1).Run();           // LOCK_CAR_DOORS: unlocked, anyone may take it (and the bar answers: WatchCars)
    Local e;
    e.handle = h, e.role = Role::CAR, e.health = v->Health();
    s.ents.push_back(e);
    return true;
}

// the ghettoblaster on the ground: a script object of no mission (the mission objects' sync announces only the ones a
// mission's cleanup lists), of the second mission kind so no save keeps it, with no collision: nobody trips on it
bool SpawnRadio(Scene& s, const BarSpot& at) {
    if (!IsModelLoaded(kRadioModel) || !HasRoom(ObjectPool(), kKeepObjects, "bar life")) return false;
    float lift = 0.0f;
    if (void* mi = ModelInfoOf(kRadioModel))
        if (void* col = Field<void*>(mi, 0x14)) lift = -Field<float>(col, 0x08);  // CColModel's box: its bottom
    int h = -1;
    Cmd(0x029B).I(kRadioModel).F(at.x).F(at.y).F(at.z + lift).Out(&h).Run();  // CREATE_OBJECT_NO_OFFSET
    CObject* o = h >= 0 ? GetObject(h) : nullptr;
    if (!o) return false;
    Field<uint8_t>(o, 0x13C) = 6;  // OBJECT_MISSION2
    Cmd(0x0382).I(h).I(0).Run();   // SET_OBJECT_COLLISION off
    Cmd(0x0453).I(h).F(0.0f).F(0.0f).F(at.heading).Run();  // SET_OBJECT_ROTATION
    Local e;
    e.handle = h, e.role = Role::RADIO, e.spot = at;
    s.ents.push_back(e);
    return true;
}

// the models a scene wants asked for; true once all are in (or the wait is over: what is in is used)
bool ModelsIn(Scene& s) {
    bool all = true;
    for (int m : s.models) all &= IsModelLoaded(m);
    return all || NowMs() - s.startMs > kModelWaitMs;
}
// its people's IFPs, the same
bool BlocksIn(Scene& s) {
    bool all = true;
    for (const char* b : s.blocks) all &= BlockReady(b);
    return all || NowMs() - s.startMs > kModelWaitMs;
}
void Want(Scene& s, int model) {
    model = model < 0 ? -model : model;
    for (int m : s.models)
        if (m == model) return;
    s.models.push_back(model);
    RequestModel(model, 2);
}
int Pick(const int16_t* list) {
    int n = 0;
    while (list[n]) ++n;
    return n ? list[SeedRand() % n] : 0;
}
int PickMan(const int16_t* list) {
    for (int i = 0; i < 8; ++i)
        if (int m = Pick(list); m > 0) return m;
    return 0;
}
bool In(int model) { return IsModelLoaded(model < 0 ? -model : model); }

// ----- outside: what its people do, by the bar's part of the map, in order (the first ones at level 1); a group of
// two (a couple, two by a car, the radio's) counts two
using A = Anchor;
struct Slot {
    Role role;
    Anchor where[3];  // the anchors it takes, the first kind first
    int kinds;
    bool two;
};
const Slot kRural[] = {  // the country's and the desert's: no radio, no dancing
    {Role::DRUNK_SIT, {A::WALL, A::BACK, A::DOOR}, 3, false},
    {Role::SMOKER, {A::WALL, A::DOOR, A::BACK}, 3, false},     // an old man or a trucker leaning, smoking
    {Role::CHATTER, {A::CAR}, 1, true},                         // two talking quietly by a bike or a pick-up
    {Role::PISSER, {A::BACK}, 1, false},                        // behind the bar
    {Role::DRUNK_SIT, {A::BACK, A::WALL, A::DOOR}, 3, false},
};
const Slot kHood[] = {  // the neighbourhood's: a radio by the lowriders, a group drinking, one in the side alley
    {Role::RAPPER, {A::RADIO}, 1, true},  // with a dancer beside the radio
    {Role::DRINKER, {A::DOOR, A::CAR}, 2, false},
    {Role::DRINKER, {A::DOOR, A::CAR}, 2, false},
    {Role::SMOKER, {A::DOOR, A::BACK}, 2, false},
    {Role::PISSER, {A::BACK}, 1, false},
};
const Slot kNight[] = {  // the city's by night: a couple at the door, smokers on the pavement, a drunk; music at a club
    {Role::CHATTER, {A::DOOR}, 1, true},
    {Role::SMOKER, {A::WALL, A::DOOR}, 2, false},
    {Role::DRUNK_LEAN, {A::WALL, A::BACK, A::DOOR}, 3, false},
    {Role::DANCER, {A::RADIO}, 1, true},  // a club's only: two dancing by the radio
    {Role::DRINKER, {A::DOOR}, 1, false},
};

struct OutGroup {
    const Slot* slot;
    int models[2]{};
    int count = 1;
};
struct OutPlan {
    std::vector<int> cars;
    std::vector<OutGroup> groups;
};
OutPlan g_outPlan;

bool HasAnchor(const Bar& bar, const Slot& sl) {
    for (int i = 0; i < bar.anchorCount; ++i)
        for (int k = 0; k < sl.kinds; ++k)
            if (bar.anchors[i].kind == sl.where[k]) return true;
    return false;
}

void StartOutside(int b, int level, int hour) {
    g_out = Scene{};
    g_out.bar = b, g_out.startMs = NowMs(), g_out.hour = (uint8_t)hour, g_out.level = (uint8_t)level;
    g_seed = 0x9E3779B9u ^ (uint32_t)(b * 7919 + hour * 131);  // every game the same cars and people this hour
    const Bar& bar = Bars()[b];
    bool night = Evening();
    int cars = std::min((night ? kCarsNight : kCarsDay)[level], bar.parkingCount);
    int people = (night ? kStreetNight : kStreetDay)[level];
    g_outPlan = {};
    for (int i = 0; i < cars; ++i) g_outPlan.cars.push_back(Pick(bar.cars)), Want(g_out, g_outPlan.cars.back());
    const Slot* prof = bar.biome == Biome::RURAL ? kRural : bar.biome == Biome::HOOD ? kHood : kNight;
    int profN = bar.biome == Biome::RURAL ? (int)std::size(kRural) : bar.biome == Biome::HOOD ? (int)std::size(kHood) : (int)std::size(kNight);
    static const Slot kMore{Role::DRINKER, {A::DOOR, A::WALL, A::BACK}, 3, false};
    bool radio = false;
    for (int i = 0; people > 0 && i < profN + 6; ++i) {
        const Slot& sl = i < profN ? prof[i] : kMore;  // the profile's, then more drinking at the door
        bool atRadio = sl.where[0] == A::RADIO;
        if ((atRadio && (!bar.music || radio)) || !HasAnchor(bar, sl)) continue;
        OutGroup g;
        g.slot = &sl, g.count = sl.two && people >= 2 ? 2 : 1;
        if (atRadio && g.count < 2) continue;
        for (int k = 0; k < g.count; ++k) {
            g.models[k] = sl.role == Role::PISSER ? PickMan(bar.people) : Pick(bar.people);
            if (!g.models[k]) g.models[k] = Pick(bar.people);
            Want(g_out, g.models[k]);
        }
        BlocksOf(sl.role, g_out.blocks);
        if (atRadio) radio = true, Want(g_out, kRadioModel), BlocksOf(Role::DANCER, g_out.blocks);
        if (sl.role == Role::DRINKER || sl.role == Role::CHATTER) BlocksOf(Role::DRINKER, g_out.blocks);
        people -= g.count;
        g_outPlan.groups.push_back(g);
    }
    for (const char* blk : g_out.blocks) BlockReady(blk);
}

// the heading a person takes on an anchor: its back to the wall to sit, lean or smoke; facing it to relieve himself
float HeadingFor(Role role, const OutAnchor& a) {
    bool backToWall = role == Role::DRUNK_SIT || role == Role::DRUNK_LEAN || role == Role::SMOKER;
    if (backToWall) return a.kind == A::WALL ? a.at.heading : Turned(a.at.heading, 180.0f);
    if (role == Role::PISSER) return a.kind == A::WALL ? Turned(a.at.heading, 180.0f) : a.at.heading;
    return a.at.heading;
}

void BuildOutside(int b, int level) {
    const Bar& bar = Bars()[b];
    // the cars: the bar's spots in this hour's order, each checked right before (ground, 3.5 m clear)
    std::vector<int> order(bar.parkingCount);
    for (int i = 0; i < bar.parkingCount; ++i) order[i] = i;
    for (int i = bar.parkingCount - 1; i > 0; --i) std::swap(order[i], order[SeedRand() % (i + 1)]);
    std::vector<CVector> parked;
    std::string carLog, pedLog;
    size_t k = 0;
    for (int model : g_outPlan.cars) {
        if (!IsModelLoaded(model)) continue;
        while (k < order.size()) {
            BarSpot at;
            int i = order[k++];
            if (!CarSpotFree(bar.parking[i], at) || !SpawnCar(g_out, model, at)) continue;
            parked.push_back(At(at));
            carLog += Format(" #%d(%.1f %.1f %.1f h%.0f)", i, at.x, at.y, at.z, at.heading);
            break;
        }
    }
    // the people: each group on the first free anchor of its kinds (from this hour's), checked right before
    std::vector<bool> used(bar.anchorCount, false);
    std::vector<CVector> taken;
    auto apart = [&](const BarSpot& s) {
        for (const CVector& t : taken)
            if ((t - At(s)).Length() < 1.2f) return false;
        return true;
    };
    auto byCar = [&](const BarSpot& s) {
        for (const CVector& c : parked)
            if ((c - At(s)).Length() < 3.5f) return true;
        return false;
    };
    auto facing = [&](const BarSpot& s, float otherwise) {  // the nearest of the others within 4 m, else as it was
        float best = 4.0f, h = otherwise;
        for (const CVector& t : taken)
            if (float d = (t - At(s)).Length(); d < best && d > 0.1f) best = d, h = HeadingOf(Flat(t - At(s)));
        return h;
    };
    int people = 0, radio = 0;
    for (const OutGroup& g : g_outPlan.groups) {
        const Slot& sl = *g.slot;
        if (!In(g.models[0])) continue;
        int start = bar.anchorCount ? (int)(SeedRand() % bar.anchorCount) : 0;
        bool done = false;
        for (int kind = 0; kind < sl.kinds && !done; ++kind)
            for (int n = 0; n < bar.anchorCount && !done; ++n) {
                int i = (start + n) % bar.anchorCount;
                const OutAnchor& a = bar.anchors[i];
                BarSpot at;
                if (used[i] || a.kind != sl.where[kind] || (a.kind == A::CAR && !byCar(a.at))) continue;
                if (!PersonSpotFree(a.at, at) || !apart(at)) continue;
                used[i] = true;
                if (a.kind == A::RADIO) {
                    // the radio on the anchor, the two either side of it facing it
                    CVector side = DirOf(Turned(a.at.heading, 90.0f));
                    int placed = 0;
                    for (int s2 = 0; s2 < 2; ++s2) {
                        BarSpot d{at.x + side.x * (s2 ? -1.3f : 1.3f), at.y + side.y * (s2 ? -1.3f : 1.3f), at.z, 0}, ok;
                        if (!In(g.models[s2]) || !PersonSpotFree(d, ok) || !apart(ok)) continue;
                        ok.heading = HeadingOf(Flat(At(at) - At(ok)));
                        Role r = s2 == 0 ? sl.role : Role::DANCER;
                        if (SpawnPed(g_out, g.models[s2], ok, r, 0)) {
                            taken.push_back(At(ok)), ++placed;
                            pedLog += Format(" %s@radio(%.1f %.1f)", RoleName(r), ok.x, ok.y);
                        }
                    }
                    if (placed && SpawnRadio(g_out, at)) ++radio, taken.push_back(At(at));
                    people += placed, done = true;
                    continue;
                }
                at.heading = HeadingFor(sl.role, a);
                BarSpot second{};
                bool two = false;
                if (g.count == 2 && In(g.models[1])) {
                    // the other of the pair a step beside, along the wall or the car
                    CVector side = DirOf(Turned(a.at.heading, 90.0f));
                    for (float off : {1.3f, -1.3f}) {
                        BarSpot d{at.x + side.x * off, at.y + side.y * off, at.z, 0};
                        if (PersonSpotFree(d, second) && apart(second)) {
                            two = true;
                            break;
                        }
                    }
                }
                if (two) {
                    at.heading = HeadingOf(Flat(At(second) - At(at)));
                    second.heading = HeadingOf(Flat(At(at) - At(second)));
                } else if (sl.role == Role::DRINKER || sl.role == Role::CHATTER) {
                    at.heading = facing(at, a.kind == A::DOOR ? Turned(a.at.heading, 180.0f) : a.at.heading);
                }
                static const char* const kKinds[] = {"door", "wall", "back", "car", "radio"};
                if (SpawnPed(g_out, g.models[0], at, sl.role, 0)) {
                    taken.push_back(At(at)), ++people;
                    pedLog += Format(" %s@%s#%d(%.1f %.1f h%.0f)", RoleName(sl.role), kKinds[(int)a.kind], i, at.x, at.y, at.heading);
                }
                if (two && SpawnPed(g_out, g.models[1], second, sl.role, 0)) {
                    taken.push_back(At(second)), ++people;
                    pedLog += Format(" %s@%s#%d+(%.1f %.1f h%.0f)", RoleName(sl.role), kKinds[(int)a.kind], i, second.x, second.y, second.heading);
                }
                done = true;
            }
    }
    static const char* const kBiomes[] = {"rural", "neighbourhood", "night"};
    LOGI("Bar life: %s (%s), outside: %zu parked cars%s; %d people%s; radio %s (level %d, %s)", bar.name,
         kBiomes[(int)bar.biome], parked.size(), carLog.c_str(), people, pedLog.c_str(), radio ? "yes" : "no", level,
         Evening() ? "evening" : "day");
}

// ----- inside: the room's spots by kind, in this order (the first ones at level 1); dancing only at a bar with a dance
// floor, two of them (three in the evening); the country's more at the counter and the tables, drinking
struct InPlan {
    std::vector<std::pair<int, int>> people;  // the spot, the model
    int bartender = 0;
};
InPlan g_inPlan;

void StartInside(int b, int level, RoomMeasured& r, int hour) {
    g_in = Scene{};
    g_in.bar = b, g_in.room = true, g_in.startMs = NowMs(), g_in.hour = (uint8_t)hour, g_in.level = (uint8_t)level;
    g_seed = 0x85EBCA6Bu ^ (uint32_t)(b * 7919 + hour * 131);
    const Bar& bar = Bars()[b];
    g_inPlan = {};
    using K = SpotKind;
    static const K kTown[] = {K::COUNTER, K::POOL, K::SEAT, K::DANCE, K::COUNTER, K::WATCH, K::TABLE, K::DANCE, K::SEAT,
                              K::COUNTER, K::DANCE, K::TABLE, K::SEAT, K::POOL, K::COUNTER, K::TABLE, K::WATCH};
    static const K kCountry[] = {K::COUNTER, K::COUNTER, K::TABLE, K::POOL, K::COUNTER, K::WATCH, K::TABLE, K::SEAT,
                                 K::COUNTER, K::TABLE, K::TABLE, K::COUNTER};
    bool rural = bar.biome == Biome::RURAL;
    int n = std::min(kInside[level], (int)r.spots.size());
    int danceMax = bar.danceFloor ? (Evening() ? 3 : 2) : 0, dancing = 0;
    std::vector<bool> used(r.spots.size(), false);
    auto take = [&](K kind) {
        if (kind == K::DANCE && dancing >= danceMax) return false;
        int cnt = (int)r.spots.size(), start = cnt ? (int)(SeedRand() % cnt) : 0;
        for (int j = 0; j < cnt; ++j) {
            int i = (start + j) % cnt;
            if (used[i] || r.spots[i].kind != kind) continue;
            used[i] = true, dancing += kind == K::DANCE;
            g_inPlan.people.push_back({i, Pick(bar.people)}), Want(g_in, g_inPlan.people.back().second);
            BlocksOf(kind == K::COUNTER ? Role::COUNTER : kind == K::TABLE ? Role::TABLE : kind == K::SEAT ? Role::SEAT
                     : kind == K::POOL ? Role::POOL : kind == K::WATCH ? Role::WATCH : Role::DANCER, g_in.blocks);
            if (kind == K::POOL) Want(g_in, kCueModel);
            return true;
        }
        return false;
    };
    const K* seq = rural ? kCountry : kTown;
    int seqN = rural ? (int)std::size(kCountry) : (int)std::size(kTown);
    for (int i = 0; i < seqN && (int)g_inPlan.people.size() < n; ++i) take(seq[i]);
    for (K kind : {K::COUNTER, K::TABLE, K::SEAT, K::WATCH, K::POOL, K::DANCE})  // the sequence's kinds ran out: any
        while ((int)g_inPlan.people.size() < n && take(kind)) {}
    if (bar.bartender && r.bartender) g_inPlan.bartender = bar.bartender, Want(g_in, bar.bartender), BlocksOf(Role::BARTENDER, g_in.blocks);
    for (const char* blk : g_in.blocks) BlockReady(blk);
}

void BuildInside(const Bar& bar, const RoomMeasured& r) {
    int n = 0, kinds[6]{};
    bool rural = bar.biome == Biome::RURAL;
    for (const auto& [i, model] : g_inPlan.people) {
        const RoomSpot& s = r.spots[i];
        if (!In(model) || !NoPlayerNear(At(s.at), 1.0f)) continue;
        using K = SpotKind;
        Role role = s.kind == K::COUNTER ? Role::COUNTER : s.kind == K::TABLE ? Role::TABLE : s.kind == K::SEAT ? Role::SEAT
                    : s.kind == K::POOL ? Role::POOL : s.kind == K::WATCH ? Role::WATCH : Role::DANCER;
        BarSpot at = s.at;
        if (s.kind == K::SEAT) at.z = r.room->floorZ;
        if (SpawnPed(g_in, model, at, role, r.room->area, rural)) ++n, ++kinds[(int)s.kind];
    }
    bool bartender = r.bartender && g_inPlan.bartender && SpawnPed(g_in, g_inPlan.bartender, *r.room->bartender, Role::BARTENDER, r.room->area);
    LOGI("Bar life: %s, inside (room %d): %d customers (counter %d, table %d, seated %d, pool %d, watching %d, dancing %d), "
         "bartender %s", bar.name, r.room->area, n, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5],
         bartender ? "yes" : "no");
}

// ----- life and danger
void Panic(Scene& s, const CVector& from, bool room, const BarRoom* r) {
    s.panicked = true;
    int n = 0;
    for (Local& e : s.ents) {
        if (e.role == Role::CAR || e.role == Role::RADIO || e.role == Role::HOSTILE || !Cmd(0x056D).I(e.handle).Run()) continue;
        CPed* p = GetPed(e.handle);
        if (!p) continue;  // the bottle or the cigarette stays in the hand (it goes with the person, in Forget)
        if (e.role == Role::SEAT) Cmd(0x04D7).I(e.handle).I(0).Run(), Cmd(0x0619).I(e.handle).I(1).Run();  // off the chair
        Cmd(0x0638).I(e.handle).I(0).Run();  // SET_CHAR_STAY_IN_SAME_PLACE off
        Cmd(0x0792).I(e.handle).Run();       // CLEAR_CHAR_TASKS_IMMEDIATELY
        if (room && (e.role == Role::BARTENDER || SeedRand() % 100 < 40)) {
            Cmd(0x04EB).I(e.handle).I(15000).Run();  // TASK_DUCK
        } else if (room) {
            Cmd(0x05D3).I(e.handle).F(r->door.x).F(r->door.y).F(r->door.z).I(7).I(20000).Run();  // TASK_GO_STRAIGHT_TO_COORD, sprinting
        } else {
            // TASK_FLEE_POINT: ped, x, y, z, radius, time (main.scm: lv f f f f i). 0x05DD takes a ped to flee
            // from (lv lv f i): the point's x read as a ped's handle crashed in CPool::GetAt
            Cmd(0x05DA).I(e.handle).F(from.x).F(from.y).F(from.z).F(60.0f).I(-1).Run();
        }
        ++n;
    }
    LOGI("Bar life: danger %s %s: %d people react", room ? "inside" : "outside", Bars()[s.bar].name, n);
}

void Live(Scene& s) {
    uint64_t now = NowMs();
    for (Local& e : s.ents) {
        bool orders = e.role == Role::COUNTER && !strcmp(e.anim, "Barcustom_loop");
        if (!orders && e.role != Role::BARTENDER && e.role != Role::POOL) continue;
        if (now < e.nextMs || !Cmd(0x056D).I(e.handle).Run()) continue;
        if (!e.inOnce) {
            static const char* const kServe[] = {"Barserve_glass", "Barserve_bottle", "Barserve_give", "Barserve_order"};
            if (e.role == Role::POOL) Play(e, "POOL_ChalkCue", "POOL", false);  // the chalk on the cue
            else Play(e, orders ? (SeedRand() % 2 ? "Barcustom_order" : "Barcustom_get") : kServe[SeedRand() % 4], "BAR", false);
            e.inOnce = true, e.nextMs = now + 3500;
        } else {
            Play(e, e.anim, e.block, true);
            e.inOnce = false, e.nextMs = now + 8000 + SeedRand() % 12000;
        }
    }
}

// ----- a parked car taken. Our player getting in (at the door or in the seat), driving it off or hitting it: the
// bar answers once. The car our player drives away is no more the bar's: out of its scene (it stays past 80 m) and an
// ordinary car of the network (Vehicles::ReleaseLocal; Vehicles announces a car with a player inside already).
constexpr int TASK_ENTER_CAR_AS_PASSENGER = 700, TASK_ENTER_CAR_AS_DRIVER = 701;
constexpr float kAngryGone = 100.0f;  // the hostiles and the one who took the car back go past this from our player

CVehicle* Entering(CPlayerPed* me) {
    void* intel = me->Intelligence();
    if (!intel) return nullptr;
    for (int t : {TASK_ENTER_CAR_AS_DRIVER, TASK_ENTER_CAR_AS_PASSENGER})
        if (void* task = CallMethod<0x681740, void*>((uint8_t*)intel + 4, t))  // CTaskManager::FindActiveTaskByType
            return Field<CVehicle*>(task, 0x0C);                                  // CTaskComplexEnterCar::m_Car
    return nullptr;
}

bool PlayerInside(CVehicle* v) {  // ours or another's
    if (v->Driver() && v->Driver()->IsPlayer()) return true;
    for (int i = 0; i < 8; ++i)
        if (v->Passengers()[i] && v->Passengers()[i]->IsPlayer()) return true;
    return false;
}

int WeaponModel(int type) {
    void* info = type ? Call<0x743C60, void*>(type, (uint8_t)1) : nullptr;  // CWeaponInfo::GetWeaponInfo, standard skill
    return info ? Field<int32_t>(info, 0x0C) : -1;                            // m_nModelId1
}

// Grove Street's: one runs to the car, pulls our player out of the driver's seat (the enter task as the driver does
// it: CTaskComplexEnterCarAsDriver jacks whoever sits there), drives it away and goes past 100 m
struct Retake {
    int ped = -1, car = -1;
    bool driving = false, wandering = false, parked = false;
    uint64_t sinceMs = 0, driveMs = 0;
    CVector from{}, door{};  // where it got in; the bar's door, to walk back to
    CVector node{};  // the road's nearest car node: out of the car park first, the wander after (no nodes in a lot)
};
Retake g_retake;

void EndRetake(bool alive) {
    if (alive && g_retake.ped >= 0 && Cmd(0x056D).I(g_retake.ped).Run()) {
        if (CPed* p = GetPed(g_retake.ped)) LetGo(p);
        Cmd(0x009B).I(g_retake.ped).Run();  // DELETE_CHAR (out of the car first if it drives: the game's own way)
    }
    if (alive && g_retake.car >= 0 && Cmd(0x056E).I(g_retake.car).Run()) {
        CVehicle* v = GetVehicle(g_retake.car);
        if (v && !PlayerInside(v)) Cmd(0x00A6).I(g_retake.car).Run();  // DELETE_CAR
    }
    g_retake = Retake{};
}

void UpdateRetake(CPlayerPed* me) {
    if (g_retake.ped < 0) return;
    CPed* p = Cmd(0x056D).I(g_retake.ped).Run() ? GetPed(g_retake.ped) : nullptr;
    CVehicle* v = g_retake.car >= 0 && Cmd(0x056E).I(g_retake.car).Run() ? GetVehicle(g_retake.car) : nullptr;
    CVector at = me->GetPosition();
    if (!p || p->Health() <= 0.0f) {  // it died on the way: the car is our player's
        if (v) Vehicles::Instance().ReleaseLocal(v), Cmd(0x01C3).I(g_retake.car).Run();
        g_retake.car = -1;
        if (!p || (p->GetPosition() - at).Length() > kAngryGone) EndRetake(true);
        return;
    }
    if (v && !g_retake.driving && v->Driver() == p) {
        // out to the road first: TASK_CAR_DRIVE_TO_COORD (ped, car, x, y, z, speed, mode, model, style 2: round the
        // cars) to the nearest car node; the wander from a car park found no road and stood there (the bots' check)
        CVector c = v->GetPosition();
        float nx = c.x, ny = c.y, nz = c.z;
        Cmd(0x02C1).F(c.x).F(c.y).F(c.z).Out(&nx).Out(&ny).Out(&nz).Run();  // GET_CLOSEST_CAR_NODE
        g_retake.node = {nx, ny, nz};
        Cmd(0x05D1).I(g_retake.ped).I(g_retake.car).F(nx).F(ny).F(nz).F(10.0f).I(0).I(0).I(2).Run();
        g_retake.driving = true, g_retake.driveMs = NowMs(), g_retake.from = c;
        LOGI("Bar life: the car taken back, driven away");
    }
    // boxed in (a fence between the car park and the road, the parked cars round it: the AI drives straight for the
    // nearest node): 20 s and not 8 m away, it leaves the car there locked, back with the bar, and walks to the door
    if (v && g_retake.driving && !g_retake.parked && v->Driver() == p && NowMs() - g_retake.driveMs > 20000 &&
        (v->GetPosition() - g_retake.from).Length() < 8.0f) {
        Cmd(0x05CD).I(g_retake.ped).I(g_retake.car).Run();  // TASK_LEAVE_CAR
        Cmd(0x020A).I(g_retake.car).I(2).Run();             // LOCK_CAR_DOORS: locked
        g_retake.parked = g_retake.wandering = true;
        LOGI("Bar life: the car taken back could not get out: left there locked");
    }
    if (g_retake.parked && !p->InVehicle() && g_retake.door.x != 0.0f) {
        Cmd(0x05D3).I(g_retake.ped).F(g_retake.door.x).F(g_retake.door.y).F(g_retake.door.z).I(4).I(20000).Run();  // walking
        g_retake.door = {};
    }
    // on the road (or 20 s on the way): TASK_CAR_DRIVE_WANDER (ped, car, speed, style 2), away for good
    if (v && g_retake.driving && !g_retake.wandering &&
        ((v->GetPosition() - g_retake.node).Length() < 8.0f || NowMs() - g_retake.driveMs > 20000)) {
        Cmd(0x05D2).I(g_retake.ped).I(g_retake.car).F(18.0f).I(2).Run();
        g_retake.wandering = true;
    }
    // our player got away with it (25 m from the one running after it, or 25 s): the car is our player's
    if (v && !g_retake.driving && (PlayerInside(v) && ((v->GetPosition() - p->GetPosition()).Length() > 25.0f ||
                                                          NowMs() - g_retake.sinceMs > 25000))) {
        Vehicles::Instance().ReleaseLocal(v), Cmd(0x01C3).I(g_retake.car).Run();  // MARK_CAR_AS_NO_LONGER_NEEDED
        Cmd(0x0792).I(g_retake.ped).Run();  // CLEAR_CHAR_TASKS_IMMEDIATELY: it gives up
        g_retake.car = -1;
        LOGI("Bar life: %s got away with the car", v->Driver() == me ? "our player" : "another player");
    }
    CVector far = v && g_retake.driving ? v->GetPosition() : p->GetPosition();
    if ((far - at).Length() > kAngryGone) EndRetake(true);
}

// what a hostile takes, by the bar: n-th of the ones who go
int HostileWeapon(Reprisal r, int nth, bool female) {
    static const int kToys[] = {0, 10, 11, 12, 13};  // fists, the dildos, the vibrators
    static const int kCountryMelee[] = {5, 6, 4}, kCountryGun[] = {25, 26, 22};  // bat, shovel, knife; shotgun, sawn-off, pistol
    static const int kCityGun[] = {22, 23, 28, 32}, kCityMelee[] = {4, 0};       // pistol, silenced, Micro-SMG, Tec-9; knife, fists
    switch (r) {
        case Reprisal::TOYS: return kToys[SeedRand() % 5];
        case Reprisal::COUNTRY: return nth == 0 ? kCountryMelee[SeedRand() % 3] : kCountryGun[SeedRand() % 3];
        case Reprisal::CITY: return nth == 0 && !female ? kCityGun[SeedRand() % 4] : kCityMelee[SeedRand() % 2];
        default: return 0;
    }
}

void GoFor(Local& e, int target) {  // armed (when its weapon's model is in) and after the player who took the car
    if (e.weapon > 0) {
        Cmd(0x01B2).I(e.handle).I(e.weapon).I(e.weapon >= 22 ? 120 : 1).Run();  // GIVE_WEAPON_TO_CHAR
        Cmd(0x01B9).I(e.handle).I(e.weapon).Run();                               // SET_CURRENT_CHAR_WEAPON
    }
    if (target >= 0 && Cmd(0x056D).I(target).Run()) Cmd(0x05E2).I(e.handle).I(target).Run();  // TASK_KILL_CHAR_ON_FOOT
    e.weapon = -1;
}

// taker: our player, or another player's copy (its game told us, or it drives off in it here)
void React(CPed* taker, CVehicle* car, int carHandle, const char* why) {
    const Bar& bar = Bars()[g_out.bar];
    g_out.angry = true;
    g_out.target = GetPedRef(taker);
    // the nearest of the street's people to the car, 30 m at most
    std::vector<std::pair<float, size_t>> near;
    for (size_t i = 0; i < g_out.ents.size(); ++i) {
        const Local& e = g_out.ents[i];
        if (e.role == Role::CAR || e.role == Role::RADIO || !Cmd(0x056D).I(e.handle).Run()) continue;
        CPed* p = GetPed(e.handle);
        if (!p || p->Health() <= 0.0f) continue;
        if (float d = (p->GetPosition() - car->GetPosition()).Length(); d < 30.0f) near.push_back({d, i});
    }
    std::sort(near.begin(), near.end());
    if (near.empty()) {
        LOGI("Bar life: %s, a parked car %s: nobody near to answer", bar.name, why);
        return;
    }
    auto calm = [](Local& e) {  // out of its loop, the bottle or the cigarette away
        if (CPed* p = GetPed(e.handle)) LetGo(p);
        if (e.role == Role::SEAT) Cmd(0x04D7).I(e.handle).I(0).Run(), Cmd(0x0619).I(e.handle).I(1).Run();
        Cmd(0x0792).I(e.handle).Run();       // CLEAR_CHAR_TASKS_IMMEDIATELY
        Cmd(0x0638).I(e.handle).I(0).Run();  // SET_CHAR_STAY_IN_SAME_PLACE off
    };
    if (bar.reprisal == Reprisal::RETAKE) {
        if (g_retake.ped >= 0) return;
        Local e = g_out.ents[near[0].second];
        calm(e);
        Cmd(0x05CB).I(e.handle).I(carHandle).I(20000).Run();  // TASK_ENTER_CAR_AS_DRIVER: our player pulled out if inside
        g_retake.ped = e.handle, g_retake.car = carHandle, g_retake.sinceMs = NowMs();
        g_retake.door = bar.door + Flat(bar.out - bar.door) * 2.0f;
        // both out of the scene: they go with the retake, not with the bar (past 100 m)
        g_out.ents.erase(g_out.ents.begin() + (long)near[0].second);
        for (size_t i = 0; i < g_out.ents.size(); ++i)
            if (g_out.ents[i].handle == carHandle && g_out.ents[i].role == Role::CAR) {
                g_out.ents.erase(g_out.ents.begin() + (long)i);
                break;
            }
        LOGI("Bar life: %s, a parked car %s: one of Grove Street's goes to take it back", bar.name, why);
        return;
    }
    int n = std::min((int)near.size(), Chance(50) ? 2 : 1);
    std::string what;
    for (int k = 0; k < n; ++k) {
        Local& e = g_out.ents[near[k].second];
        calm(e);
        e.role = Role::HOSTILE;
        int w = HostileWeapon(bar.reprisal, k, e.female);
        int model = WeaponModel(w);
        e.weapon = w, e.armMs = NowMs() + 3000;
        if (model > 0) Want(g_out, model);  // asked for: given once in (CStreaming), never before
        if (model <= 0 || IsModelLoaded(model)) GoFor(e, g_out.target);
        what += Format(" %d", w);
    }
    LOGI("Bar life: %s, a parked car %s: %d hostile (weapons%s)", bar.name, why, n, what.c_str());
}

void WatchCars(CPlayerPed* me) {
    CVehicle* entering = Entering(me);
    CVehicle* in = me->VehicleIfIn();
    for (size_t i = 0; i < g_out.ents.size(); ++i) {
        Local& e = g_out.ents[i];
        if (e.role != Role::CAR || !Cmd(0x056E).I(e.handle).Run()) continue;
        CVehicle* v = GetVehicle(e.handle);
        if (!v) continue;
        bool driving = in == v && v->Driver() == me;
        // another player drives it off (a shared scene: its copy at the wheel here, the car that game's now)
        CPed* other = v->Driver() && v->Driver() != me && v->Driver()->IsPlayer() ? v->Driver() : nullptr;
        // hit by our player or the car it drives (CPhysical::m_pDamageEntity): a passing car's knock is nobody's doing
        CEntity* by = Field<CEntity*>(v, 0xDC);
        bool hit = v->Health() < e.health - 5.0f && by && (by == (CEntity*)me || (in && by == (CEntity*)in));
        if (!g_out.angry && (entering == v || driving || hit || other)) {
            React(other ? other : me, v, e.handle, driving || other ? "driven off" : entering == v ? "being taken" : "hit");
            if (g_retake.car == GetVehicleRef(v)) return;  // the scene changed: Grove Street's took it out
        }
        if ((driving || other) && g_retake.car != e.handle) {  // out of the bar's scene, an ordinary car of the network
            int h = e.handle;
            g_out.ents.erase(g_out.ents.begin() + (long)i);
            if (driving) {
                Vehicles::Instance().ReleaseLocal(v);
                Cmd(0x01C3).I(h).Run();  // MARK_CAR_AS_NO_LONGER_NEEDED: the game's as any car
            }
            LOGI("Bar life: a parked car taken by %s: no more the bar's", driving ? "our player" : "another player");
            return;
        }
    }
    // the hostiles whose weapon was still coming
    for (Local& e : g_out.ents)
        if (e.role == Role::HOSTILE && e.weapon >= 0 && Cmd(0x056D).I(e.handle).Run()) {
            int model = WeaponModel(e.weapon);
            if (model <= 0 || IsModelLoaded(model)) GoFor(e, g_out.target);
            else if (NowMs() > e.armMs) e.weapon = 0, GoFor(e, g_out.target);  // never came: fists
        }
}

int Nearest(const CVector& at, float within) {
    int best = -1;
    float bestD = within;
    for (int i = 0; i < BarCount(); ++i)
        if (float d = (Bars()[i].door - at).Length(); d < bestD) bestD = d, best = i;
    return best;
}

// the room our player is in: the bar whose door it came through if it leads there, else the first that does
int RoomBar(CPlayerPed* me) {
    CVector at = me->GetPosition();
    int area = me->AreaCode(), first = -1;
    for (int i = 0; i < BarCount(); ++i) {
        const BarRoom* r = Bars()[i].room;
        if (!r || r->area != area || (r->door - at).Length() > kRoomReach) continue;
        if (i == g_lastBarOutside) return i;
        if (first < 0) first = i;
    }
    return first;
}

// ----- the scenes shared with the other games (2.0.4, G_BAR_SCENE: LivingSync.h). With every other player's game able to
// share them (it said HELLO), one game runs each scene: the first whose player comes near (the host, then the lower
// number, when two claim it at once). Its people and cars are announced as any (Peds, Vehicles); the others make nothing
// but the radio and see them as copies. The owner going past 80 m (out of the room) hands it to the nearest other
// player still near, who makes the same again (the same hour and level), or ends it for everyone. A game of 2.0.3 in the
// session never says HELLO: then each game keeps its own scenes local, as before.
std::set<uint8_t> g_aware;  // the players whose games share the scenes
bool g_sharing = false;     // as UpdateBars last found it
struct Theirs {             // a scene another game runs, as it said
    uint8_t owner = 0xFF;
    sync::SceneWire wire;
    std::set<int> peds, cars;  // the handles of its copies here, as last seen (gone with them if its owner leaves)
};
std::map<int, Theirs> g_theirs;  // by sync::SceneKey
struct Heir {                    // handed to us: built again as it was planned
    uint8_t hour, level, flags;
    uint64_t atMs;
};
std::map<int, Heir> g_heirs;

bool Sharing() {
    if (!Net().Online()) return false;
    bool any = false;
    for (const auto& [id, p] : Net().Peers()) {
        if (id == Net().MyId()) continue;
        if (!g_aware.count(id)) return false;
        any = true;
    }
    return any;
}

Writer Head(sync::BarOp op, int bar, bool room) {
    Writer w(proto::G_BAR_SCENE);
    w.U8((uint8_t)op);
    w.U16((uint16_t)bar);
    w.U8(room ? 1 : 0);
    return w;
}
void Tell(const Writer& w) { Net().Send(proto::CH_RELIABLE, w); }

Scene* Slot(int bar, bool room) {
    Scene& s = room ? g_in : g_out;
    return s.bar == bar && s.bar >= 0 ? &s : nullptr;
}
bool Owns(const Scene& s) { return s.bar >= 0 && s.shared && !s.viewer && s.claimMs; }
bool Settled(const Scene& s) {
    uint64_t now = NowMs();
    return (!s.shared || now - s.claimMs >= sync::kClaimSettleMs) && now >= s.notBeforeMs;
}
uint8_t FlagsOf(const Scene& s) {
    return (s.built ? sync::SF_BUILT : 0) | (s.panicked ? sync::SF_PANICKED : 0) | (s.angry ? sync::SF_ANGRY : 0);
}
CPed* PedOf(int h) { return h >= 0 && Cmd(0x056D).I(h).Run() ? GetPed(h) : nullptr; }       // DOES_CHAR_EXIST
CVehicle* CarOf(int h) { return h >= 0 && Cmd(0x056E).I(h).Run() ? GetVehicle(h) : nullptr; }  // DOES_VEHICLE_EXIST

sync::SceneWire WireOf(const Scene& s) {
    sync::SceneWire w;
    w.hour = s.hour, w.level = s.level, w.flags = FlagsOf(s);
    uint8_t my = Net().MyId();
    for (const Local& e : s.ents) {
        if (e.role == Role::RADIO) {
            w.radio = true;
            w.radioAt[0] = e.spot.x, w.radioAt[1] = e.spot.y, w.radioAt[2] = e.spot.z, w.radioAt[3] = e.spot.heading;
        } else if (e.role == Role::CAR) {
            if (CVehicle* v = CarOf(e.handle))
                if (NetVehicle* nv = Vehicles::Instance().Find(v); nv && nv->owner == my) w.cars.push_back(nv->netId);
        } else if (CPed* p = PedOf(e.handle)) {
            if (NetPed* np = Peds::Instance().Find(p); np && np->owner == my) w.peds.push_back(np->netId);
        }
    }
    return w;
}

// the owner: what it runs, on a change (built, fled, angry, people and cars announced) and every 3 s
void TellScene(Scene& s, bool now = false) {
    uint64_t t = NowMs();
    if (!Owns(s) || !Settled(s) || (!now && t - s.wireMs < 500)) return;
    s.wireMs = t;
    sync::SceneWire w = WireOf(s);
    if (!now && w.flags == s.toldFlags && w.peds.size() == s.toldPeds && w.cars.size() == s.toldCars && t - s.toldMs < 3000)
        return;
    Writer m = Head(sync::BarOp::SCENE, s.bar, s.room);
    sync::WriteScene(m, w);
    Tell(m);
    s.toldMs = t, s.toldFlags = w.flags, s.toldPeds = w.peds.size(), s.toldCars = w.cars.size();
}

// we take it on: claimed (built once nobody else claimed it in time), or handed to us (built after the old owner's
// copies are gone, nothing made again if its people already fled or went for a player)
void Claim(Scene& s) {
    s.shared = true, s.viewer = false, s.claimMs = NowMs();
    int key = sync::SceneKey(s.bar, s.room);
    g_theirs.erase(key);
    if (auto it = g_heirs.find(key); it != g_heirs.end()) {
        s.claimMs = NowMs() - sync::kClaimSettleMs;
        s.notBeforeMs = NowMs() + sync::kHandoffWaitMs;
        if (sync::Spent(it->second.flags))
            s.built = true, s.panicked = (it->second.flags & sync::SF_PANICKED) != 0, s.angry = (it->second.flags & sync::SF_ANGRY) != 0;
        g_heirs.erase(it);
        LOGI("Bar life: %s%s is ours now (handed over%s)", Bars()[s.bar].name, s.room ? "'s room" : "", s.built ? ", spent" : "");
        TellScene(s, true);
        return;
    }
    Tell(Head(sync::BarOp::CLAIM, s.bar, s.room));
}

// the scene's next owner: the nearest other player still near it (its game sharing), 0xFF: nobody
uint8_t HeirOf(const Scene& s) {
    const Bar& bar = Bars()[s.bar];
    std::vector<sync::NearPlayer> near;
    for (const auto& [id, rp] : Players::Instance().All()) {
        if (!rp.hasState || !g_aware.count(id) || (rp.state.flags & OnFootState::F_DEAD)) continue;
        if (s.room) {
            if (bar.room && rp.state.area == bar.room->area) near.push_back({id, (rp.state.pos - bar.room->door).Length()});
        } else if (rp.state.area == 0) {
            near.push_back({id, (rp.state.pos - bar.door).Length()});
        }
    }
    return sync::HandoffTo(near, Net().MyId(), s.room ? kRoomReach : sync::kSceneRange);
}

// our player leaves the scene (past 80 m, out of the room, a pause): one we run goes to the next player near it, or ends
// for everyone; then ours is deleted (its people and cars go from the others' games with it). alive: false on a world
// reset (nothing to delete, nobody to hand it to: ended)
void LeaveScene(Scene& s, bool alive) {
    if (s.bar < 0 && s.ents.empty()) return;
    if (Owns(s) && Net().Online()) {
        uint8_t to = alive ? HeirOf(s) : 0xFF;
        if (to != 0xFF) {
            Writer w = Head(sync::BarOp::HANDOFF, s.bar, s.room);
            w.U8(to), w.U8(s.hour), w.U8(s.level), w.U8(FlagsOf(s));
            Tell(w);
            Theirs& t = g_theirs[sync::SceneKey(s.bar, s.room)];
            t = Theirs{};
            t.owner = to;
            LOGI("Bar life: %s%s handed to player %d", Bars()[s.bar].name, s.room ? "'s room" : "", to);
        } else {
            Tell(Head(sync::BarOp::RELEASE, s.bar, s.room));
            LOGI("Bar life: %s%s over for everyone", Bars()[s.bar].name, s.room ? "'s room" : "");
        }
    }
    Forget(s, alive);
}

// another game runs it: ours shows the radio where its stands, tells that game of our player's dangers and of a car
// our player takes, and keeps the handles of its copies (deleted if that game leaves)
void View(Scene& s, Theirs& t, CPlayerPed* me, bool danger) {
    for (uint16_t id : t.wire.peds)
        if (int h = Peds::Instance().HandleOf(id); h >= 0) t.peds.insert(h);
    for (uint16_t id : t.wire.cars)
        if (NetVehicle* nv = Vehicles::Instance().Find(id); nv && Vehicles::Alive(*nv)) t.cars.insert(nv->handle);
    if (t.wire.radio && s.ents.empty() && !(t.wire.flags & sync::SF_PANICKED)) {
        Want(s, kRadioModel);
        BarSpot at{t.wire.radioAt[0], t.wire.radioAt[1], t.wire.radioAt[2], t.wire.radioAt[3]};
        if (IsModelLoaded(kRadioModel)) SpawnRadio(s, at);
    }
    if (danger && !s.panicTold && (t.wire.flags & sync::SF_BUILT) && !(t.wire.flags & sync::SF_PANICKED)) {
        CVector at = me->GetPosition();
        Writer w = Head(sync::BarOp::PANIC, s.bar, s.room);
        w.F32(at.x), w.F32(at.y), w.F32(at.z);
        Tell(w);
        s.panicTold = true;
    }
    if (s.room || s.takeTold || (t.wire.flags & sync::SF_ANGRY)) return;
    CVehicle* entering = Entering(me);
    CVehicle* in = me->VehicleIfIn();
    for (uint16_t id : t.wire.cars) {
        NetVehicle* nv = Vehicles::Instance().Find(id);
        if (!nv || !Vehicles::Alive(*nv)) continue;
        bool driving = in == nv->veh && nv->veh->Driver() == me;
        if (entering != nv->veh && !driving) continue;
        Writer w = Head(sync::BarOp::TAKE, s.bar, false);
        w.U16(id), w.U8(driving ? 1 : 0);
        Tell(w);
        s.takeTold = true;
        LOGI("Bar life: %s, our player takes one of its cars (player %d's scene)", Bars()[s.bar].name, t.owner);
        break;
    }
}

// true: another game runs this scene, and ours only looks on. False: ours to run (claimed now if it was nobody's)
bool Watch(Scene& s, int b, bool room, CPlayerPed* me, bool danger) {
    auto it = g_theirs.find(sync::SceneKey(b, room));
    bool theirs = it != g_theirs.end() && it->second.owner != Net().MyId() && Net().Peers().count(it->second.owner);
    if (s.bar == b && !s.viewer) return false;  // ours already: a race is settled by the messages
    if (!theirs) {
        if (s.bar == b) Forget(s, true);  // its owner let it go: ours to claim
        return false;
    }
    if (s.bar != b || !s.viewer) {
        if (s.bar >= 0) LeaveScene(s, true);
        s = Scene{};
        s.bar = b, s.room = room, s.viewer = s.shared = true, s.startMs = NowMs();
        LOGI("Bar life: %s%s is player %d's: its people and cars come as copies", Bars()[b].name, room ? "'s room" : "", it->second.owner);
    }
    View(s, it->second, me, danger);
    return true;
}

// the whole session shares the scenes now, or no more (a game of 2.0.3 came, or everyone left): ours made again the new way
void SharingChanged(bool sharing) {
    LOGI("Bar life: the scenes %s", sharing ? "are shared with the other players" : "are this game's own");
    for (Scene* s : {&g_out, &g_in})
        if (s->bar >= 0 || !s->ents.empty()) LeaveScene(*s, true);
    if (!sharing) g_theirs.clear(), g_heirs.clear();
    g_sharing = sharing;
}

// a game that ran a scene left: what Peds and Vehicles kept of its copies here goes (the next owner makes it again)
void OwnerLeft(int key, Theirs& t) {
    int peds = 0, cars = 0;
    for (int h : t.peds)
        if (CPed* p = PedOf(h); p && !p->IsPlayer()) {
            if (!p->InVehicle()) LetGo(p), Cmd(0x009B).I(h).Run(), ++peds;  // DELETE_CHAR
        }
    for (int h : t.cars)
        if (CVehicle* v = CarOf(h); v && !v->Driver()) Cmd(0x00A6).I(h).Run(), ++cars;  // DELETE_CAR: nobody in it
    if (Scene* s = Slot(key / 2, key % 2); s && s->viewer) Forget(*s, true);
    LOGI("Bar life: the owner of %s%s left: %d people and %d cars of its scene gone, claimed again", Bars()[key / 2].name,
         key % 2 ? "'s room" : "", peds, cars);
}

void HandleBar(uint8_t from, Reader& r) {
    auto op = (sync::BarOp)r.U8();
    int bar = r.U16();
    bool room = r.U8() != 0;
    if (!r.Ok() || from == Net().MyId()) return;
    if (op == sync::BarOp::HELLO) {
        if (g_aware.insert(from).second) Tell(Head(sync::BarOp::HELLO, 0, false));  // a newcomer: it hears of us too
        return;
    }
    if (bar >= BarCount() || (room && !Bars()[bar].room)) return;
    int key = sync::SceneKey(bar, room);
    uint8_t my = Net().MyId(), host = Net().HostId();
    Scene* s = Slot(bar, room);
    bool ours = s && Owns(*s);
    auto yield = [&](uint8_t to) {  // the other one keeps it: ours goes (its copies come)
        LOGI("Bar life: %s%s goes to player %d (it claimed it too)", Bars()[bar].name, room ? "'s room" : "", to);
        Forget(*s, true);
        g_theirs[key].owner = to;
    };
    switch (op) {
        case sync::BarOp::CLAIM: {
            if (ours) {
                if (sync::Winner(my, s->built || Settled(*s), from, false, host) == my) TellScene(*s, true);
                else yield(from);
                return;
            }
            Theirs& t = g_theirs[key];
            bool known = t.owner != 0xFF && Net().Peers().count(t.owner);
            if (!known) t = Theirs{}, t.owner = from;
            else if (t.owner != from) t.owner = sync::Winner(t.owner, true, from, false, host);
            return;
        }
        case sync::BarOp::SCENE: {
            sync::SceneWire w;
            if (!sync::ReadScene(r, w)) return;
            if (ours) {
                if (sync::Winner(my, true, from, true, host) == my) return TellScene(*s, true);
                yield(from);
            }
            Theirs& t = g_theirs[key];
            if (t.owner != from && t.owner != 0xFF && Net().Peers().count(t.owner) &&
                sync::Winner(t.owner, true, from, true, host) != from)
                return;
            t.owner = from, t.wire = w;
            return;
        }
        case sync::BarOp::RELEASE:
            if (auto it = g_theirs.find(key); it != g_theirs.end() && it->second.owner == from) g_theirs.erase(it);
            return;
        case sync::BarOp::HANDOFF: {
            uint8_t to = r.U8(), hour = r.U8(), level = r.U8(), flags = r.U8();
            if (!r.Ok() || hour > 23 || level < 1 || level > 3) return;
            auto it = g_theirs.find(key);
            if (it != g_theirs.end() && it->second.owner != from) return;  // not its to give
            if (to != my) {
                Theirs& t = g_theirs[key];
                t.owner = to, t.wire.flags = flags, t.wire.peds.clear(), t.wire.cars.clear();
                return;
            }
            g_theirs.erase(key);
            if (s && s->viewer) {  // our player is there: made again here once the old owner's copies are gone
                Forget(*s, true);
                g_heirs[key] = {hour, level, flags, NowMs()};
            } else {
                Tell(Head(sync::BarOp::RELEASE, bar, room));  // not near it any more (or our living world is off): over
            }
            return;
        }
        case sync::BarOp::PANIC: {
            CVector at{r.F32(), r.F32(), r.F32()};
            if (r.Ok() && ours && s->built && !s->panicked) Panic(*s, at, room, Bars()[bar].room);
            return;
        }
        case sync::BarOp::TAKE: {
            uint16_t carId = r.U16();
            uint8_t how = r.U8();
            RemotePlayer* rp = Players::Instance().Get(from);
            if (!r.Ok() || !ours || room || s->angry || !rp || !rp->ped) return;
            for (const Local& e : s->ents)
                if (CVehicle* v = e.role == Role::CAR ? CarOf(e.handle) : nullptr)
                    if (NetVehicle* nv = Vehicles::Instance().Find(v); nv && nv->netId == carId) {
                        React(rp->ped, v, e.handle, how ? "driven off by another player" : "being taken by another player");
                        return;
                    }
            return;
        }
        default: return;
    }
}
}  // namespace

bool InBarRoom(CPlayerPed* me) { return me && me->AreaCode() != 0 && RoomBar(me) >= 0; }

void UpdateBars(CPlayerPed* me, int level, bool inside) {
    if (!me || level < 1 || level > 3) return;
    bool sharing = Sharing();
    if (sharing != g_sharing) SharingChanged(sharing);
    // handed to us and not taken on in 15 s (our player went, the room not measured): over
    for (auto it = g_heirs.begin(); it != g_heirs.end();)
        if (NowMs() - it->second.atMs > 15000) Tell(Head(sync::BarOp::RELEASE, it->first / 2, it->first % 2)), it = g_heirs.erase(it);
        else ++it;
    auto plan = [&](int key, int& hour, int& lvl) {  // an heir makes it as it was planned
        auto it = g_heirs.find(key);
        hour = it != g_heirs.end() ? it->second.hour : Hour();
        lvl = it != g_heirs.end() ? it->second.level : level;
    };
    CVector at = me->GetPosition();
    bool aiming = PlayerAiming(me);
    if (inside) {
        if (g_out.bar >= 0) LeaveScene(g_out, true);
        int b = RoomBar(me);
        if (b < 0) return;
        const Bar& bar = Bars()[b];
        if (g_in.bar != b && g_in.bar >= 0) LeaveScene(g_in, true);
        bool danger = aiming || ShotWithin(bar.room->bar, kRoomDanger);
        if (sharing && Watch(g_in, b, true, me, danger)) return;
        RoomMeasured& r = MeasureRoom(bar.room);
        if (!r.done) MeasureRoomNow(r);
        if (!r.done) return;
        if (g_in.bar != b) {
            int hour, lvl;
            plan(sync::SceneKey(b, true), hour, lvl);
            StartInside(b, lvl, r, hour);
            if (sharing) Claim(g_in);
        }
        if (!g_in.built && Settled(g_in) && ModelsIn(g_in) && BlocksIn(g_in)) g_in.built = true, BuildInside(bar, r);
        if (g_in.built && !g_in.panicked && danger) Panic(g_in, at, true, bar.room);
        if (g_in.built && !g_in.panicked) Live(g_in);
        TellScene(g_in);
        return;
    }
    if (g_in.bar >= 0) LeaveScene(g_in, true);  // out of the room
    UpdateRetake(me);
    if (me->AreaCode() != 0) return;
    // the bar near the door
    if (int near = Nearest(at, 30.0f); near >= 0) g_lastBarOutside = near;
    // gone past 80 m (100 m after a car taken), or our player dead: the hostiles too
    if (g_out.bar >= 0 && ((Bars()[g_out.bar].door - at).Length() > (g_out.angry ? kAngryGone : kGoneFar) ||
                           (g_out.angry && me->Health() <= 0.0f)))
        LeaveScene(g_out, true);
    int b = g_out.bar;
    if (b < 0) {
        b = Nearest(at, kComeNear);
        for (const auto& [key, h] : g_heirs)  // handed to us: still ours to make while within 80 m
            if (key % 2 == 0 && (Bars()[key / 2].door - at).Length() <= kGoneFar) b = key / 2;
        if (b < 0) return;
    }
    const Bar& bar = Bars()[b];
    bool near = (bar.door - at).Length() < kAimNear;
    bool danger = (aiming && near) || ShotWithin(bar.door, kOutsideDanger);
    if (sharing && Watch(g_out, b, false, me, danger)) return;
    if (g_out.bar < 0) {
        int hour, lvl;
        plan(sync::SceneKey(b, false), hour, lvl);
        StartOutside(b, lvl, hour);
        if (sharing) Claim(g_out);
    }
    float gz;
    if (!g_out.built && Settled(g_out) && ModelsIn(g_out) && BlocksIn(g_out) && GroundAt(bar.door, 2.0f, gz))  // its street's ground in
        g_out.built = true, BuildOutside(g_out.bar, g_out.level);
    if (g_out.built) WatchCars(me);
    if (g_out.built && !g_out.panicked && !g_out.angry && danger) Panic(g_out, at, false, nullptr);
    TellScene(g_out);
}

void DropAllBars(bool alive) {
    EndRetake(alive);
    LeaveScene(g_out, alive);
    LeaveScene(g_in, alive);
}

void InstallBarMessages() { Net().SetHandler(proto::G_BAR_SCENE, &HandleBar); }
void BarsSessionStart() { Tell(Head(sync::BarOp::HELLO, 0, false)); }
void BarsPeerJoin(uint8_t) { Tell(Head(sync::BarOp::HELLO, 0, false)); }
void BarsPeerResync(uint8_t) {
    for (Scene* s : {&g_out, &g_in}) s->toldMs = 0;  // what we run, told again (TellScene)
}
void BarsPeerLeave(uint8_t id) {
    g_aware.erase(id);
    for (auto it = g_theirs.begin(); it != g_theirs.end();)
        if (it->second.owner == id) OwnerLeft(it->first, it->second), it = g_theirs.erase(it);
        else ++it;
}
void BarsSessionEnd() {
    g_aware.clear();
    g_theirs.clear();
    g_heirs.clear();
}

void ReleaseBarModels() {
    for (int i : g_blocks) Call<0x409C10>(IfpBase() + i);  // CStreaming::SetModelIsDeletable
    g_blocks.clear();
}

int BarCarsNow() {
    int n = 0;
    for (const Scene* s : {&g_out, &g_in})
        for (const Local& e : s->ents) n += e.role == Role::CAR;
    return n;
}
int BarPeopleNow() {
    int n = 0;
    for (const Scene* s : {&g_out, &g_in})
        for (const Local& e : s->ents) n += e.role != Role::CAR && e.role != Role::RADIO;
    return n;
}

}  // namespace coop::living
