#pragma once
// The Freeroam mode's rules (2.1.0), apart from the game: when the Mod Menu opens, what each player may do in it and what
// only the host may, the wire of its messages, and the limits that keep gta_sa.exe's pools from filling (vehicles, ramps).
// Header-only and with no game in it: tools/tests/freeroam_tests.cpp checks these very functions. The game's side is
// features/freeroam, the menu widgets/mod-menu; the names shown are there too (TR).
//
// The network: the host's switch is C_FREEROAM / S_FREEROAM (14 / 38, 2.0.4's "any vehicle may be called" with the same
// byte), the world cheats' state rides on G_CHEAT (108) as a form older games drop, ramps, heals and wanted levels on
// G_FREEROAM (198, new; a game without its handler ignores it). 15 and 40 are no message of the protocol, and 196 is the
// living world's G_PED_PROP: none of them is taken for this.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

#include "common/lib/buffer/Buffer.h"

namespace coop::freeroam {

// ---------------------------------------------------------------- the menu: when it opens

enum class Access { Open, Offline, NeedFreeroam, NotNow };
struct GameNow {
    bool online = false;
    bool freeroam = false;     // the host's switch
    bool playerReady = false;  // our player stands in a running game
    bool pauseMenu = false;    // the game's own menu is up
    bool cutscene = false;     // a scene of the story plays (its camera is the game's)
    bool onMission = false;    // a story mission runs: no reason to keep the menu shut (the user's wish)
};
inline Access MenuAccess(const GameNow& g) {
    if (!g.online) return Access::Offline;
    if (!g.freeroam) return Access::NeedFreeroam;  // the key says the host has to turn it on
    if (!g.playerReady || g.pauseMenu || g.cutscene) return Access::NotNow;
    return Access::Open;  // g.onMission counts for nothing: the menu works in story missions
}

// ---------------------------------------------------------------- limits

constexpr int kVehicleCap = 3;                // vehicles of the menu one player has out at once
constexpr uint32_t kVehicleCooldownMs = 4000;  // from one to the next
constexpr int kRampCap = 5;                    // ramps of one player at once, in every game
constexpr int kRampCooldownMin = 1, kRampCooldownMax = 30, kRampCooldownDefault = 3;  // seconds
constexpr int kRampLifeMin = 10, kRampLifeMax = 300, kRampLifeDefault = 30;          // seconds
constexpr int kMaxAmmo = 9999;
constexpr int kStars = 6;

// One player's vehicles from the menu, oldest first: over the cap the oldest one nobody sits in goes (the game's pool
// holds 255 vehicles, with traffic and the other players' copies in it).
struct SpawnLedger {
    enum class Verdict { Ok, Cooldown, AllBusy };
    std::vector<int> handles;
    uint64_t lastMs = 0;
    bool any = false;

    // alive(handle): the vehicle is still there; busy(handle): someone sits in it. evict: the handle to delete first
    // (-1 none), waitMs: how long before the next one
    template <class Alive, class Busy>
    Verdict Admit(uint64_t now, Alive alive, Busy busy, int& evict, uint32_t& waitMs, int cap = kVehicleCap,
                  uint32_t cooldownMs = kVehicleCooldownMs) {
        evict = -1, waitMs = 0;
        handles.erase(std::remove_if(handles.begin(), handles.end(), [&](int h) { return !alive(h); }), handles.end());
        if (any && now - lastMs < cooldownMs) {
            waitMs = (uint32_t)(cooldownMs - (now - lastMs));
            return Verdict::Cooldown;
        }
        if ((int)handles.size() < cap) return Verdict::Ok;
        for (int h : handles)
            if (!busy(h)) {
                evict = h;
                return Verdict::Ok;
            }
        return Verdict::AllBusy;
    }
    void Evicted(int handle) { handles.erase(std::remove(handles.begin(), handles.end(), handle), handles.end()); }
    void Add(int handle, uint64_t now) {
        handles.push_back(handle);
        lastMs = now, any = true;
    }
};

// One player's ramps, the same in each game: slots 0..254, the oldest goes over the cap, each goes at its time.
struct RampLedger {
    struct Ramp {
        uint8_t slot = 0;
        int handle = -1;  // the object here (-1: not made yet)
        uint64_t bornMs = 0;
        uint32_t lifeMs = 0;
    };
    std::vector<Ramp> ramps;  // oldest first
    uint64_t lastMs = 0;
    bool any = false;
    uint8_t next = 0;

    uint8_t NextSlot() {
        uint8_t s = next;
        next = (uint8_t)((next + 1) % 255);
        return s;
    }
    // ours: the cooldown first, then the place (evicted: the slot to take away first, -1 none)
    bool Admit(uint64_t now, uint32_t cooldownMs, int& evicted, uint32_t& waitMs, int cap = kRampCap) {
        evicted = -1, waitMs = 0;
        if (any && now - lastMs < cooldownMs) {
            waitMs = (uint32_t)(cooldownMs - (now - lastMs));
            return false;
        }
        if ((int)ramps.size() >= cap) evicted = ramps.front().slot;
        return true;
    }
    // a ramp in: one with that slot already goes first (its handle back in `old`), the oldest past the cap as well
    void Add(uint8_t slot, int handle, uint64_t now, uint32_t lifeMs, std::vector<int>& gone, int cap = kRampCap) {
        Remove(slot, gone);
        while ((int)ramps.size() >= cap) {
            gone.push_back(ramps.front().handle);
            ramps.erase(ramps.begin());
        }
        ramps.push_back({slot, handle, now, lifeMs});
        lastMs = now, any = true;
    }
    bool Remove(uint8_t slot, std::vector<int>& gone) {
        for (auto it = ramps.begin(); it != ramps.end(); ++it)
            if (it->slot == slot) {
                gone.push_back(it->handle);
                ramps.erase(it);
                return true;
            }
        return false;
    }
    // the ramps whose time is up, out of the list: their handles
    std::vector<int> Expire(uint64_t now) {
        std::vector<int> gone;
        for (auto it = ramps.begin(); it != ramps.end();)
            if (now - it->bornMs >= it->lifeMs) gone.push_back(it->handle), it = ramps.erase(it);
            else ++it;
        return gone;
    }
    std::vector<int> Clear() {
        std::vector<int> gone;
        for (const Ramp& r : ramps) gone.push_back(r.handle);
        ramps.clear();
        return gone;
    }
};

// ---------------------------------------------------------------- ramps

struct RampModel {
    uint16_t model;
    float sink;  // how far under the ground its origin goes
    float ahead; // metres before the vehicle at a stop
};
// object.dat's immovable jumps (mass 99999) and the static ones of multiobj.ide, all in the game's own files
constexpr RampModel kRamps[] = {{1655, 0.5f, 14.0f}, {1632, 0.5f, 14.0f}, {1631, 0.4f, 12.0f}, {1634, 0.3f, 12.0f}, {1660, 0.3f, 10.0f},
                                {1503, 0.4f, 10.0f}};
constexpr int kRampModels = (int)(sizeof(kRamps) / sizeof(kRamps[0]));
inline bool IsRampModel(int model) {
    for (const RampModel& r : kRamps)
        if (r.model == model) return true;
    return false;
}
inline const RampModel& RampAt(int index) { return kRamps[index >= 0 && index < kRampModels ? index : 0]; }

// Where a ramp goes ahead of a vehicle at (x, y) heading `heading` (radians, the game's: 0 faces +y) at `speed` m/s:
// farther the faster it goes (a second and a half of the way), never behind it
struct Spot {
    float x = 0, y = 0, z = 0, heading = 0;
};
inline Spot RampSpot(float x, float y, float z, float heading, float speed, const RampModel& m) {
    float d = m.ahead + std::clamp(speed, 0.0f, 60.0f) * 1.5f;
    return {x - std::sin(heading) * d, y + std::cos(heading) * d, z, heading};
}

// ---------------------------------------------------------------- G_FREEROAM

enum Op : uint8_t {
    OP_RAMP_ADD = 1,    // u8 slot, u16 model, f32 x y z, f32 heading (radians), u16 seconds
    OP_RAMP_DEL = 2,    // u8 slot
    OP_RAMPS_GONE = 3,  // the sender's ramps all go
    OP_HEAL = 4,        // host: u8 to, u8 armour too
    OP_WANTED = 5,      // host: u8 to, u8 stars
};

struct RampAdd {
    uint8_t slot = 0;
    uint16_t model = 0;
    float x = 0, y = 0, z = 0, heading = 0;
    uint16_t lifeS = kRampLifeDefault;

    void Write(Writer& w) const {
        w.U8(OP_RAMP_ADD);
        w.U8(slot);
        w.U16(model);
        w.F32(x), w.F32(y), w.F32(z), w.F32(heading);
        w.U16(lifeS);
    }
    // after the op: false for a ramp no game should make (another model, off the map, a life out of the limits)
    bool Read(Reader& r) {
        slot = r.U8();
        model = r.U16();
        x = r.F32(), y = r.F32(), z = r.F32(), heading = r.F32();
        lifeS = r.U16();
        return r.Ok() && slot < 255 && IsRampModel(model) && std::fabs(x) < 4000.0f && std::fabs(y) < 4000.0f && z > -100.0f &&
               z < 2000.0f && std::fabs(heading) < 100.0f && lifeS >= kRampLifeMin && lifeS <= kRampLifeMax;
    }
};

struct Targeted {  // OP_HEAL, OP_WANTED
    uint8_t op = OP_HEAL, to = 0, value = 0;
    void Write(Writer& w) const {
        w.U8(op);
        w.U8(to);
        w.U8(value);
    }
    bool Read(uint8_t opRead, Reader& r) {
        op = opRead, to = r.U8(), value = r.U8();
        return r.Ok() && (op != OP_WANTED || value <= kStars);
    }
};
// a heal or stars for another player: the host's word alone, and only for the one it names
inline bool AcceptTargeted(uint8_t from, uint8_t hostId, uint8_t to, uint8_t me) { return from == hostId && to == me && from != me; }
// the sender's own ramps: any player's (each places its own), never one in another's name
inline bool AcceptRamp(uint8_t from, uint8_t me) { return from != me; }

// ---------------------------------------------------------------- the world: cheats, gravity, weather, clock

// The world cheats the menu switches, all toggles of CCheat::m_aCheatsActive (the one-shot weathers are the host's weather
// below): traffic, people, themes, cars. Cheats.cpp's WorldCheat holds them all.
constexpr uint8_t kGlobalCheats[] = {11, 14, 16, 27, 28, 30, 31, 32, 33, 35, 39, 40, 41, 42, 43, 44, 45,
                                     46, 47, 48, 49, 53, 54, 55, 56, 69, 70, 74, 75};
// for our player alone, in our game: 61 health, 62 oxygen, 65 never wanted, 67 mega punch, 60 mega jump, 68 never hungry,
// 72 ammo, 73 aiming while driving, 71 adrenaline (toggles); 3, 0, 1, 2, 63, 64, 79, 80, 83, 36, 37, 38 once
constexpr uint8_t kPersonalToggles[] = {61, 62, 65, 67, 60, 68, 72, 73, 71};
constexpr uint8_t kPersonalOnce[] = {3, 0, 1, 2, 63, 64, 79, 80, 83, 36, 37, 38};
template <size_t N>
constexpr bool In(const uint8_t (&list)[N], int id) {
    for (uint8_t v : list)
        if (v == id) return true;
    return false;
}
inline bool IsGlobalCheat(int id) { return In(kGlobalCheats, id); }
inline bool IsPersonalCheat(int id) { return In(kPersonalToggles, id) || In(kPersonalOnce, id); }

constexpr float kGravity = 0.008f;  // the game's own (0x863984)
constexpr float kGravities[] = {0.008f, 0.004f, 0.0016f, 0.012f};  // normal, low, the moon's, heavy
inline float SafeGravity(float g) { return std::isfinite(g) ? std::clamp(g, 0.001f, 0.03f) : kGravity; }

constexpr uint8_t kStateMark = 0xFF;  // G_CHEAT's first byte: no cheat's id, an older game drops the message
constexpr uint8_t kStateVersion = 1;
struct GlobalState {
    std::vector<uint8_t> on;  // the global cheats on, in kGlobalCheats' order
    float gravity = kGravity;
    bool clockPaused = false;  // the host keeps the hour where it is

    bool operator==(const GlobalState& o) const { return on == o.on && gravity == o.gravity && clockPaused == o.clockPaused; }
    void Write(Writer& w) const {
        w.U8(kStateMark);
        w.U8(kStateVersion);
        w.U8((uint8_t)on.size());
        for (uint8_t id : on) w.U8(id);
        w.F32(gravity);
        w.U8(clockPaused ? 1 : 0);
    }
    // after kStateMark: false for a state to drop (another version, a cheat that is not a global one)
    bool Read(Reader& r) {
        if (r.U8() != kStateVersion) return false;
        uint8_t n = r.U8();
        on.clear();
        if (n > sizeof(kGlobalCheats)) return false;
        for (uint8_t i = 0; i < n && r.Ok(); ++i) {
            uint8_t id = r.U8();
            if (!IsGlobalCheat(id) || std::find(on.begin(), on.end(), id) != on.end()) return false;
            on.push_back(id);
        }
        gravity = SafeGravity(r.F32());
        clockPaused = r.U8() != 0;
        return r.Ok();
    }
    bool Has(int id) const { return std::find(on.begin(), on.end(), (uint8_t)id) != on.end(); }
};
// the world's state is the host's: anyone else's is dropped, and a partner's own switch is put back to it
inline bool AcceptGlobal(uint8_t from, uint8_t hostId) { return from == hostId; }
// what a partner's game switches to come to the host's state: the cheats whose state differs (ApplyCheat toggles them)
inline std::vector<uint8_t> ToSwitch(const GlobalState& host, const std::vector<uint8_t>& ours) {
    std::vector<uint8_t> out;
    for (uint8_t id : kGlobalCheats) {
        bool want = host.Has(id), have = std::find(ours.begin(), ours.end(), id) != ours.end();
        if (want != have) out.push_back(id);
    }
    return out;
}

constexpr int kWeathers = 23;  // the game's weather types 0..22
inline bool ValidWeather(int w) { return w >= 0 && w < kWeathers; }
inline bool ValidClock(int h, int m) { return h >= 0 && h <= 23 && m >= 0 && m <= 59; }
// the world's weather and hour are the host's (G_WORLD_STATE from the host alone, features/time-weather): a partner's
// menu shows them and changes nothing
inline bool MayChangeWorld(bool isHost) { return isHost; }

// ---------------------------------------------------------------- traffic and people, each player's own

constexpr int kDensities[] = {0, 25, 50, 75, 100, 150, 200};  // percent of the density the game (or its mission) has
inline int NextDensity(int percent, int step) {
    int n = (int)std::size(kDensities), at = 4;
    for (int i = 0; i < n; ++i)
        if (kDensities[i] == percent) at = i;
    return kDensities[std::clamp(at + step, 0, n - 1)];
}
// The game's multiplier as its scripts set it (a mission empties a street), ours on top: a value someone else wrote is
// the new base, and the host still sends its mission's base, never its own taste (Missions' policy)
struct DensityScale {
    float base = 1.0f, written = -1.0f;
    int percent = 100;  // the Mod Menu's
    int extra = 100;    // F9's, Experimental (the player's own taste, on top of the menu's)
    float Apply(float current) {
        if (current != written) base = current;
        written = base * (float)percent * (float)extra / 10000.0f;
        return written;
    }
    float Base(float current) const { return current == written ? base : current; }
};

// ---------------------------------------------------------------- our player

inline int StepStars(int stars, int step) { return std::clamp(stars + step, 0, kStars); }
inline int SafeAmmo(int ammo) { return std::clamp(ammo, 1, kMaxAmmo); }
// a weapon type of the game the menu gives: 1..46 but the three unused (19, 20, 21)
inline bool ValidWeapon(int type) { return type >= 1 && type <= 46 && (type < 19 || type > 21); }
struct WeaponGroup {
    uint8_t slot;  // the ped's weapon slot
    uint8_t types[9];
    uint8_t count;
};
constexpr WeaponGroup kWeaponGroups[] = {
    {1, {2, 3, 4, 5, 6, 7, 8, 9}, 8},  // melee
    {2, {22, 23, 24}, 3},              // handguns
    {3, {25, 26, 27}, 3},              // shotguns
    {4, {28, 29, 32}, 3},              // sub-machine guns
    {5, {30, 31}, 2},                  // assault rifles
    {6, {33, 34}, 2},                  // rifles
    {7, {35, 36, 37, 38}, 4},          // heavy
    {8, {16, 17, 18, 39}, 4},          // thrown
    {9, {41, 42, 43}, 3},              // special
    {10, {10, 11, 12, 13, 14, 15}, 6}, // gifts
    {11, {44, 45, 46}, 3},             // goggles, the parachute
    {0, {1}, 1},                       // brass knuckles
};
constexpr int kWeaponGroupCount = (int)(sizeof(kWeaponGroups) / sizeof(kWeaponGroups[0]));
inline bool WholeWeapon(int type) { return type <= 15 || type >= 44 || type == 40; }  // no rounds to count

// CJ's figures: CStats' floats (0..81) and ints (120..342), 0 to 1000 as the game keeps them
struct Stat {
    uint16_t id;
    bool integer;
    uint8_t group;  // 0 the body, 1 driving, 2 weapons, 3 the rest
};
constexpr Stat kStats[] = {{22, false, 0},  {23, false, 0},  {21, false, 0},  {25, false, 0},  {68, false, 3}, {225, true, 0},
                           {160, true, 1},  {229, true, 1},  {230, true, 1},  {223, true, 1},  {69, false, 2}, {70, false, 2},
                           {71, false, 2},  {72, false, 2},  {73, false, 2},  {74, false, 2},  {75, false, 2}, {76, false, 2},
                           {77, false, 2},  {78, false, 2},  {79, false, 2},  {81, false, 3}};
constexpr int kStatCount = (int)(sizeof(kStats) / sizeof(kStats[0]));
inline bool StatIndexValid(int id, bool integer) { return integer ? id >= 120 && id <= 342 : id >= 0 && id <= 81; }
inline float StepStat(float value, int step) { return std::clamp(std::round(value / 50.0f) * 50.0f + 50.0f * (float)step, 0.0f, 1000.0f); }

// ---------------------------------------------------------------- tuning: every part of the game on any car

enum PartGroup : uint8_t {
    PART_SPOILER, PART_HOOD, PART_ROOF, PART_SKIRT, PART_LAMPS, PART_NITRO, PART_EXHAUST, PART_WHEELS, PART_STEREO,
    PART_HYDRAULICS, PART_FRONT_BUMPER, PART_REAR_BUMPER, PART_VENTS, PART_BULLBARS, PART_GROUPS
};
struct PartList {
    uint8_t group;
    std::vector<uint16_t> ids;
};
// The 171 parts a player picks (1000..1193 but the right halves below), each in one group
inline const std::vector<PartList>& Parts() {
    static const std::vector<PartList> parts = {
        {PART_SPOILER, {1000, 1001, 1002, 1003, 1014, 1015, 1016, 1023, 1049, 1050, 1058, 1060, 1138, 1139, 1146, 1147, 1158, 1162, 1163, 1164}},
        {PART_HOOD, {1004, 1005, 1011, 1012}},
        {PART_ROOF, {1006, 1032, 1033, 1035, 1038, 1053, 1054, 1055, 1061, 1067, 1068, 1088, 1091, 1103, 1128, 1130, 1131}},
        {PART_SKIRT, {1007, 1026, 1031, 1036, 1039, 1042, 1047, 1048, 1056, 1057, 1069, 1070, 1090, 1093, 1106, 1108, 1118, 1119, 1122,
                      1133, 1134}},
        {PART_LAMPS, {1013, 1024}},
        {PART_NITRO, {1008, 1009, 1010}},
        {PART_EXHAUST, {1018, 1019, 1020, 1021, 1022, 1028, 1029, 1034, 1037, 1043, 1044, 1045, 1046, 1059, 1064, 1065, 1066, 1089, 1092,
                        1104, 1105, 1113, 1114, 1126, 1127, 1129, 1132, 1135, 1136}},
        {PART_WHEELS, {1025, 1073, 1074, 1075, 1076, 1077, 1078, 1079, 1080, 1081, 1082, 1083, 1084, 1085, 1096, 1097, 1098}},
        {PART_STEREO, {1086}},
        {PART_HYDRAULICS, {1087}},
        {PART_FRONT_BUMPER, {1117, 1152, 1153, 1155, 1157, 1160, 1165, 1166, 1169, 1170, 1171, 1172, 1173, 1174, 1175, 1179, 1181, 1182,
                             1185, 1188, 1189, 1190, 1191}},
        {PART_REAR_BUMPER, {1140, 1141, 1148, 1149, 1150, 1151, 1154, 1156, 1159, 1161, 1167, 1168, 1176, 1177, 1178, 1180, 1183, 1184,
                            1186, 1187, 1192, 1193}},
        {PART_VENTS, {1143, 1145}},
        {PART_BULLBARS, {1100, 1109, 1110, 1111, 1112, 1115, 1116, 1123, 1125}},
    };
    return parts;
}
// carmods.dat's links: the game puts the right half on with the left (CVehicle::AddVehicleUpgrade, CLinkedUpgradeList)
// and keeps only the left on the car's list, so the right halves are never picked on their own. {left, right}
constexpr uint16_t kLinkedParts[][2] = {{1143, 1142}, {1145, 1144}, {1007, 1017}, {1070, 1072}, {1069, 1071}, {1047, 1051},
                                        {1048, 1052}, {1026, 1027}, {1031, 1030}, {1090, 1094}, {1093, 1095}, {1036, 1040},
                                        {1039, 1041}, {1056, 1062}, {1057, 1063}, {1108, 1107}, {1042, 1099}, {1133, 1102},
                                        {1122, 1101}, {1106, 1124}, {1118, 1120}, {1119, 1121}, {1134, 1137}};
constexpr int kFirstPart = 1000, kLastPart = 1193;
inline int LeftHalfOf(int part) {  // the part a right half goes on with, or the part itself
    for (const auto& l : kLinkedParts)
        if (l[1] == part) return l[0];
    return part;
}
inline int GroupOf(int part) {
    part = LeftHalfOf(part);
    for (const PartList& l : Parts())
        if (std::find(l.ids.begin(), l.ids.end(), (uint16_t)part) != l.ids.end()) return l.group;
    return -1;
}
// What a mod shop calls a part: its shopping.dat text key (the game's text, in the game's language), and the car it was
// made for (Wheel Arch Angels', Loco Low Co.'s: several share a name, "Alien Exhaust"), 0 for Transfender's own
struct PartName {
    uint16_t id;
    const char* key;  // "" where no shop sells it
    int16_t car;
};
constexpr PartName kPartNames[] = {
        {1000, "BMMARS", 0}, {1001, "BMMABBS", 0}, {1002, "BMMARBS", 0}, {1003, "BMMABS", 0}, {1004, "BMBMBS", 0},
        {1005, "BMBLBS", 0}, {1006, "BMBRS", 0}, {1007, "BMWNG1", 0}, {1008, "BMBLN", 0}, {1009, "BMBSM", 0},
        {1010, "BMBTN", 0}, {1011, "BMBMCS", 0}, {1012, "BMBLCS", 0}, {1013, "BMBRSL", 0}, {1014, "BMLARBS", 0},
        {1015, "BMLRS", 0}, {1016, "BMMRS", 0}, {1018, "BMBUE", 0}, {1019, "BMBTE", 0}, {1020, "BMBLE", 0}, {1021, "BMBME", 0},
        {1022, "BMBSE", 0}, {1023, "BMMBS", 0}, {1024, "BMBSSL", 0}, {1025, "GENWH6", 0}, {1026, "SULASI", 560},
        {1028, "SULAE", 560}, {1029, "SULCE", 560}, {1031, "SULCSI", 560}, {1032, "SULARV", 560}, {1033, "SULCRV", 560},
        {1034, "LGDAE", 562}, {1035, "LGDCRV", 562}, {1036, "LGDASI", 562}, {1037, "LGDCE", 562}, {1038, "LGDARV", 562},
        {1039, "LGDCSI", 562}, {1042, "BRDWNG1", 575}, {1043, "BRDEXH2", 575}, {1044, "BRDEXH1", 575}, {1045, "FLSCE", 565},
        {1046, "FLSAE", 565}, {1047, "FLSASI", 565}, {1048, "FLSCSI", 565}, {1049, "FLSAS", 565}, {1050, "FLSCS", 565},
        {1053, "FLSCRV", 565}, {1054, "FLSARV", 565}, {1055, "STRARV", 561}, {1056, "STRASI", 561}, {1057, "SRTCSI", 561},
        {1058, "STRAS", 561}, {1059, "STRCE", 561}, {1060, "STRCS", 561}, {1061, "STRCRV", 561}, {1064, "STRAE", 561},
        {1065, "JSTAE", 559}, {1066, "JSTCE", 559}, {1067, "JSTARV", 559}, {1068, "JSTCRV", 559}, {1069, "JSTASI", 559},
        {1070, "JSTCSI", 559}, {1073, "SRW6", 0}, {1074, "SRW3", 0}, {1075, "SRW2", 0}, {1076, "LRDW4", 0}, {1077, "LRDW1", 0},
        {1078, "LRDW3", 0}, {1079, "SRW1", 0}, {1080, "SRW5", 0}, {1081, "SRW4", 0}, {1082, "GENWH1", 0}, {1083, "LRDW2", 0},
        {1084, "LRDW5", 0}, {1085, "GENWH2", 0}, {1086, "STEREO", 0}, {1087, "HYDRAU", 0}, {1088, "URAARV", 558},
        {1089, "URACE", 558}, {1090, "URAASI", 558}, {1091, "URACRV", 558}, {1092, "URAAE", 558}, {1093, "URACSI", 558},
        {1096, "GENWH3", 0}, {1097, "GENWH4", 0}, {1098, "GENWH5", 0}, {1100, "REMCG", 534}, {1103, "BLDCR", 536},
        {1104, "BLDE1", 536}, {1105, "BLDE2", 536}, {1106, "REMCA2", 534}, {1108, "BLDCS", 536}, {1109, "SLARB1", 535},
        {1110, "SLARB2", 535}, {1111, "", 535}, {1112, "", 535}, {1113, "SLAE1", 535}, {1114, "SLAE2", 535},
        {1115, "SLAFB1", 535}, {1116, "SLAFB2", 535}, {1117, "SLAFF", 535}, {1118, "SLACT", 535}, {1119, "SLAWC", 535},
        {1122, "REMCA", 534}, {1123, "REMCB", 534}, {1125, "REMCL", 534}, {1126, "REME1", 534}, {1127, "REME2", 534},
        {1128, "BLDVH", 536}, {1129, "SAVEX1", 567}, {1130, "SAVHA", 567}, {1131, "SAVST", 567}, {1132, "SAVEX2", 567},
        {1133, "SAVCS", 567}, {1134, "TORWNG", 576}, {1135, "TOREX2", 576}, {1136, "TOREX1", 576}, {1138, "SULAS", 560},
        {1139, "SULCS", 560}, {1140, "SULCRF", 560}, {1141, "SULARF", 560}, {1143, "BMBOBV", 0}, {1145, "BMBSBV", 0},
        {1146, "LGDCS", 562}, {1147, "LGDAS", 562}, {1148, "LGDCRF", 562}, {1149, "LGDARF", 562}, {1150, "FLSARF", 565},
        {1151, "FLSCRF", 565}, {1152, "FLSCFF", 565}, {1153, "FLSAFF", 565}, {1154, "STRARF", 561}, {1155, "STRAFF", 561},
        {1156, "STRCRF", 561}, {1157, "STRCFF", 561}, {1158, "JSTCS", 559}, {1159, "JSTARF", 559}, {1160, "JSTAFF", 559},
        {1161, "JSTCRF", 559}, {1162, "JSTAS", 559}, {1163, "URACUB", 558}, {1164, "URAAUB", 558}, {1165, "URACFF", 558},
        {1166, "URAAFF", 558}, {1167, "URACRF", 558}, {1168, "URAARF", 558}, {1169, "SULAFF", 560}, {1170, "SULCFF", 560},
        {1171, "LGDAFF", 562}, {1172, "LGDCFF", 562}, {1173, "JSTCFF", 559}, {1174, "BRDFBM1", 575}, {1175, "BRDFBM2", 575},
        {1176, "BRDRBM1", 575}, {1177, "BRDRBM2", 575}, {1178, "REMRF2", 534}, {1179, "REMFF1", 534}, {1180, "REMRF1", 534},
        {1181, "BLDFF2", 536}, {1182, "BLDFF1", 536}, {1183, "BLDRF2", 536}, {1184, "BLDRF1", 536}, {1185, "REMFF2", 534},
        {1186, "SAVRF2", 567}, {1187, "SAVRF1", 567}, {1188, "SAVFF2", 567}, {1189, "SAVFF1", 567}, {1190, "TORFB2", 576},
        {1191, "TORFB1", 576}, {1192, "TORRB1", 576}, {1193, "TORRB2", 576},
};
inline const PartName* NameOfPart(int part) {
    for (const PartName& n : kPartNames)
        if (n.id == part) return &n;
    return nullptr;
}
constexpr int kVehicleAutomobile = 0;
inline bool RemoteControlled(int model) { return model == 441 || model == 464 || model == 465 || model == 501 || model == 564 || model == 594; }
// A part the menu may put on that car: any of the 194 on a car that is not a toy. Where the car's model has no frame for
// the part, CVehicle::AddUpgrade is never reached (app/patches HookAddUpgrade: it crashed RwFrameAddChild) and nothing
// goes on; `standard`: the game's own mod shops offer it (CVehicleModelInfo::IsValidModForVehicle)
inline bool PartAllowed(int part, int vehicleSubClass, int vehicleModel) {
    return part >= kFirstPart && part <= kLastPart && GroupOf(part) >= 0 && vehicleSubClass == kVehicleAutomobile && !RemoteControlled(vehicleModel);
}
// another game's car shows a part its owner put on it: the shops' own, or one the menu allows on such a car
inline bool ShowPart(int part, bool standard, int vehicleSubClass, int vehicleModel) {
    return part >= kFirstPart && part <= kLastPart && (standard || PartAllowed(part, vehicleSubClass, vehicleModel));
}
constexpr int kCarColours = 127;  // the game's colour table, 0..126
inline int StepColour(int c, int step) { return ((c + step) % kCarColours + kCarColours) % kCarColours; }
constexpr int kPaintjobs = 3;  // what the menu offers: -1 none, 0..2
inline int StepPaintjob(int p, int step) { return ((p + 1 + step) % (kPaintjobs + 1) + kPaintjobs + 1) % (kPaintjobs + 1) - 1; }
constexpr int kMaxDirt = 15;  // the game's levels of dirt on a car, 0 clean; the menu shows them as cleanliness
inline int DirtLevel(float dirt) { return dirt > 0.0f ? (int)std::min(dirt, (float)kMaxDirt) : 0; }
inline int CleanPercent(int dirt) { return ((kMaxDirt - dirt) * 100 + kMaxDirt / 2) / kMaxDirt; }

// ---------------------------------------------------------------- teleports to places

enum PlaceGroup : uint8_t { PLACE_MAP, PLACE_INTERIOR, PLACE_MISSION, PLACE_UNUSED, PLACE_GROUPS };
struct Place {
    uint8_t group;
    int8_t area;  // the interior (0 outside)
    float x, y, z, heading;  // where the feet go, facing heading (degrees)
};
// The names are in widgets/mod-menu (PlaceName, by index). Interiors as the game's own doors lead into them (the street
// side of each); the unused ones are the game's own scenes no door leads to (Liberty City's piece, the Andromeda's hold).
constexpr Place kPlaces[] = {
    // the map
    {PLACE_MAP, 0, 2495.0f, -1668.0f, 13.3f, 90.0f},     // Grove Street
    {PLACE_MAP, 0, 1481.0f, -1771.0f, 18.8f, 0.0f},      // Los Santos city hall
    {PLACE_MAP, 0, 1754.2f, -2620.0f, 13.6f, 0.0f},      // Los Santos airport
    {PLACE_MAP, 0, 1415.0f, -807.0f, 85.0f, 180.0f},     // the Vinewood sign's hill
    {PLACE_MAP, 0, -2319.0f, -1632.0f, 484.0f, 30.0f},   // Mount Chiliad (where the free spawner put a BF-400 on the summit's flat: ground 483)
    {PLACE_MAP, 0, -1272.1f, -614.3f, 14.2f, 0.0f},      // San Fierro airport
    {PLACE_MAP, 0, -2026.0f, 156.0f, 29.0f, 270.0f},     // Doherty's garage
    {PLACE_MAP, 0, -2672.0f, 1268.0f, 55.4f, 180.0f},    // the Gant Bridge
    {PLACE_MAP, 0, 2027.0f, 1008.0f, 10.8f, 270.0f},     // the Strip
    {PLACE_MAP, 0, 1287.0f, 1420.0f, 10.8f, 0.0f},       // Las Venturas airport
    {PLACE_MAP, 0, 340.0f, 2472.0f, 16.5f, 0.0f},        // Verdant Meadows
    {PLACE_MAP, 0, 214.0f, 1822.0f, 17.6f, 0.0f},        // Area 69's gate
    {PLACE_MAP, 0, -689.0f, 939.0f, 13.6f, 90.0f},       // Toreno's ranch
    {PLACE_MAP, 0, -910.0f, 2685.0f, 42.4f, 180.0f},     // Tierra Robada's dam
    // interiors
    {PLACE_INTERIOR, 3, 2496.0f, -1693.9f, 1014.7f, 180.0f},  // CJ's house
    {PLACE_INTERIOR, 1, 2527.7f, -1679.4f, 1015.5f, 270.0f},  // Sweet's house
    {PLACE_INTERIOR, 2, 2454.7f, -1700.9f, 1013.5f, 0.0f},    // Ryder's house
    {PLACE_INTERIOR, 6, 246.8f, 63.9f, 1003.6f, 0.0f},        // the Los Santos police
    {PLACE_INTERIOR, 10, 246.4f, 109.2f, 1003.2f, 0.0f},      // the San Fierro police
    {PLACE_INTERIOR, 3, 288.7f, 169.4f, 1007.2f, 0.0f},       // the Las Venturas police
    {PLACE_INTERIOR, 1, 286.1f, -40.6f, 1001.5f, 0.0f},       // Ammu-Nation
    {PLACE_INTERIOR, 5, 772.1f, -3.9f, 1000.7f, 0.0f},        // Ganton's gym
    {PLACE_INTERIOR, 17, 493.4f, -22.7f, 1000.7f, 0.0f},      // the Alhambra
    {PLACE_INTERIOR, 1, 2233.8f, 1712.2f, 1011.8f, 180.0f},   // Caligula's casino
    {PLACE_INTERIOR, 10, 2016.3f, 1017.8f, 996.9f, 90.0f},    // the Four Dragons casino
    {PLACE_INTERIOR, 3, -2636.7f, 1402.9f, 906.5f, 0.0f},     // Jizzy's
    {PLACE_INTERIOR, 15, 2214.4f, -1150.5f, 1025.8f, 270.0f}, // the Jefferson motel
    {PLACE_INTERIOR, 14, -1464.5f, 1557.7f, 1052.5f, 0.0f},   // the Kickstart stadium
    {PLACE_INTERIOR, 15, -1398.1f, 937.6f, 1036.5f, 0.0f},    // the Blood Bowl stadium
    {PLACE_INTERIOR, 7, -1266.6f, -216.3f, 1050.6f, 123.0f},  // the 8-Track stadium (where its own door puts the player: one surface, the track's, 1049.8)
    {PLACE_INTERIOR, 3, -2029.8f, -106.7f, 1035.2f, 180.0f},  // the driving school
    // story missions' interiors
    {PLACE_MISSION, 2, 2543.5f, -1308.4f, 1026.7f, 90.0f},    // Big Smoke's crack palace
    {PLACE_MISSION, 5, 1267.7f, -781.3f, 1091.9f, 270.0f},    // Madd Dogg's mansion
    {PLACE_MISSION, 3, 384.8f, 173.8f, 1008.4f, 90.0f},       // the planning department
    {PLACE_MISSION, 1, 963.4f, 2108.3f, 1011.0f, 90.0f},      // the meat factory
    {PLACE_MISSION, 17, -959.6f, 1848.6f, 9.0f, 0.0f},        // inside the Sherman dam
    {PLACE_MISSION, 6, -2240.5f, 137.1f, 1035.4f, 270.0f},    // Zero's RC shop
    {PLACE_MISSION, 10, -975.9f, 1061.0f, 1345.7f, 90.0f},    // the RC battlefield
    {PLACE_MISSION, 8, 2807.6f, -1171.9f, 1025.6f, 0.0f},     // a burglary's house
    {PLACE_MISSION, 5, 2352.3f, -1181.0f, 1028.0f, 90.0f},    // the Burning Desire house
    // the game's unused scenes
    {PLACE_UNUSED, 1, -794.8f, 497.7f, 1376.2f, 0.0f},        // Liberty City
    {PLACE_UNUSED, 9, 315.7f, 984.9f, 1958.9f, 0.0f},         // the Andromeda's hold
    {PLACE_UNUSED, 1, 2.4f, 33.1f, 1199.8f, 0.0f},            // the Shamal's cabin
    {PLACE_UNUSED, 18, 1302.5f, -1.8f, 1001.0f, 90.0f},       // a warehouse
    {PLACE_UNUSED, 1, 1412.6f, -1.8f, 1000.9f, 90.0f},        // another warehouse
    // Added after the first lists (their names follow in the same order, in widgets/mod-menu). Each place is where the game's
    // own door (the ENEX of data\maps) would put the player, 0.9 m above the door's z: no door of the map leads to the unused.
    {PLACE_UNUSED, 12, 2324.4f, -1147.5f, 1050.6f, 0.0f},     // 45 the big safe house (SVLABIG)
    {PLACE_UNUSED, 17, 377.1f, -192.4f, 1000.5f, 0.0f},       // 46 Rusty Brown's Ring Donuts (FDDONUT)
    {PLACE_UNUSED, 7, 315.8f, -142.4f, 999.6f, 0.0f},         // 47 the two-floor Ammu-Nation (AMMUN4)
    {PLACE_UNUSED, 3, 1494.4f, 1305.6f, 1093.2f, 0.0f},       // 48 the bike school (BIKESCH)
    {PLACE_UNUSED, 3, 940.9f, -17.0f, 1001.1f, 0.0f},         // 49 brothel 1 (BROTHL1)
    {PLACE_UNUSED, 3, 964.1f, -53.2f, 1001.1f, 90.0f},        // 50 brothel 2 (BROTHL2)
    {PLACE_UNUSED, 6, 744.5f, 1437.7f, 1102.6f, 0.0f},        // 51 brothel 3 (BROTHEL)
    {PLACE_UNUSED, 4, -27.3f, -29.3f, 1003.4f, 0.0f},         // 52 a 24/7 (X711S2)
    {PLACE_UNUSED, 6, -26.7f, -55.7f, 1003.4f, 0.0f},         // 53 a 24/7 (X7_11S)
    {PLACE_UNUSED, 10, 6.1f, -29.3f, 1003.4f, 0.0f},          // 54 a 24/7 (X711S3)
    {PLACE_UNUSED, 16, -25.1f, -139.1f, 1003.4f, 0.0f},       // 55 a 24/7 (X7_11C)
    {PLACE_UNUSED, 17, -25.9f, -185.9f, 1003.4f, 0.0f},       // 56 a 24/7 (X7_11D)
    {PLACE_UNUSED, 18, -30.9f, -89.6f, 1003.4f, 0.0f},        // 57 a 24/7 (X7_11B)
    {PLACE_UNUSED, 16, -1396.5f, 1245.8f, 1039.3f, 0.0f},     // 58 the sumo stadium (no door: the ring's platform, its collision top 1038.4)
    {PLACE_INTERIOR, 4, -1320.9f, -602.4f, 1056.0f, 123.0f},  // 59 the dirt track stadium (DIRBIKE's place, on its road: ground 1055.0, the door's z is 7 m over it)
    {PLACE_MISSION, 3, 516.3f, -16.6f, 1001.4f, 0.0f},        // 60 OG Loc's house (OGLOCS)
    {PLACE_MISSION, 1, 2138.6f, 1599.5f, 1008.3f, 270.0f},    // 61 Caligula's vault (MAFCAS2)
    {PLACE_MISSION, 1, 2268.7f, 1647.5f, 1084.1f, 270.0f},    // 62 Caligula's second vault (MAFCAS2)
    {PLACE_MISSION, 1, 244.4f, 305.0f, 999.1f, 270.0f},       // 63 Denise's house (GF1)
    {PLACE_MISSION, 2, 271.9f, 306.6f, 999.2f, 134.0f},       // 64 Katie's house (GF2)
    {PLACE_MISSION, 3, 291.3f, 310.0f, 999.1f, 90.0f},        // 65 Helena's house (GF3)
    {PLACE_MISSION, 4, 302.2f, 300.7f, 999.1f, 0.0f},         // 66 Michelle's house (GF4)
    {PLACE_MISSION, 5, 322.2f, 302.5f, 999.1f, 0.0f},         // 67 Barbara's house (GF5)
    {PLACE_MISSION, 6, 344.9f, 305.0f, 999.1f, 270.0f},       // 68 Millie's house (GF6)
};
constexpr int kPlaceCount = (int)(sizeof(kPlaces) / sizeof(kPlaces[0]));

// The interiors made to be driven in: the stadiums (Dirt Track, 8-Track, Kickstart, Blood Bowl, the sumo's), each a circle
// over the objects of data\maps\interior\stadint.ipl. Interior numbers are shared with other buildings (15 is the Jefferson
// motel's too), so the place counts as much as the number. The free spawner brings its vehicle in there.
struct VehicleZone {
    int8_t area;
    float x, y, radius;
};
constexpr VehicleZone kVehicleZones[] = {
    {4, -1420.0f, -690.0f, 150.0f},   // Dirt Track
    {7, -1380.0f, -240.0f, 150.0f},   // 8-Track
    {14, -1420.0f, 1605.0f, 120.0f},  // Kickstart
    {15, -1405.0f, 1000.0f, 170.0f},  // Blood Bowl
    {16, -1396.5f, 1245.8f, 150.0f},  // the sumo's
};
inline bool VehicleInterior(int area, float x, float y) {
    for (const VehicleZone& z : kVehicleZones)
        if (z.area == area && std::hypot(x - z.x, y - z.y) <= z.radius) return true;
    return false;
}
// A place the teleport takes: an interior 0..18 (the game has those), inside the map's square, above the sea's bed
inline bool ValidPlace(const Place& p) {
    return p.group < PLACE_GROUPS && p.area >= 0 && p.area <= 18 && std::fabs(p.x) <= 3000.0f && std::fabs(p.y) <= 3000.0f &&
           p.z > -50.0f && p.z < 2100.0f && p.heading >= 0.0f && p.heading < 360.0f;
}

// Where our player stood last on safe ground: on its feet, alive, not falling. The teleport comes back there.
struct SafeSpot {
    float x = 0, y = 0, z = 0, heading = 0;
    int8_t area = 0;
    bool valid = false;
};
struct SafeTracker {
    SafeSpot spot;
    uint64_t lastMs = 0;
    void Note(uint64_t now, bool alive, bool onGround, bool inVehicle, float x, float y, float z, float heading, int8_t area) {
        if (!alive || !onGround || inVehicle || now - lastMs < 500) return;
        spot = {x, y, z, heading, area, true};
        lastMs = now;
    }
};

// A teleport to a place in steps, a frame each: PLACE (the scene loaded, the player put there), then SETTLE until its
// feet stand on the place's ground; with no ground found in time, or the player falling past it, BACK to the safe spot.
class TeleportGuard {
public:
    enum class Phase { Idle, Placing, Settling, Done, Returned };
    enum class Do { Nothing, Place, Return, Finish };
    static constexpr uint32_t kSettleMs = 3000, kStableMs = 500;
    static constexpr float kGroundSlack = 3.0f, kFall = 8.0f;

    bool Start(const SafeSpot& from, const Place& to, uint64_t now) {
        if (!from.valid || !ValidPlace(to)) return false;
        m_from = from, m_to = to, m_phase = Phase::Placing, m_since = now, m_stableSince = 0;
        return true;
    }
    // groundFound / groundZ: the ground under the place now; playerZ, area: our player's
    Do Step(uint64_t now, bool groundFound, float groundZ, float playerZ, int8_t area) {
        switch (m_phase) {
            case Phase::Placing:
                m_phase = Phase::Settling, m_since = now;
                return Do::Place;
            case Phase::Settling: {
                bool fell = playerZ < m_to.z - kFall;
                bool ground = groundFound && std::fabs(groundZ - m_to.z) <= kGroundSlack && playerZ > groundZ - 2.0f && area == m_to.area;
                if (fell || (!ground && now - m_since > kSettleMs)) {
                    m_phase = Phase::Returned;
                    return Do::Return;
                }
                if (!ground) {
                    m_stableSince = 0;
                    return Do::Nothing;
                }
                if (!m_stableSince) m_stableSince = now;
                if (now - m_stableSince < kStableMs) return Do::Nothing;
                m_phase = Phase::Done;
                return Do::Finish;
            }
            default: return Do::Nothing;
        }
    }
    void Cancel() { m_phase = Phase::Idle; }
    Phase Now() const { return m_phase; }
    bool Busy() const { return m_phase == Phase::Placing || m_phase == Phase::Settling; }
    const SafeSpot& From() const { return m_from; }
    const Place& To() const { return m_to; }

private:
    Phase m_phase = Phase::Idle;
    SafeSpot m_from;
    Place m_to{};
    uint64_t m_since = 0, m_stableSince = 0;
};

// ---------------------------------------------------------------- the camera: following a player, flying free

constexpr float kSpectateRange = 250.0f;  // a copy farther off is not in our game's streaming: go there first
inline bool MaySpectate(bool copyHere, float distance, bool sameArea, bool cutscene) {
    return copyHere && sameArea && !cutscene && distance <= kSpectateRange;
}
// The free camera within kFreeCamRange of our player, whose world is the one streamed in. Heading 0 looks along +y.
constexpr float kFreeCamRange = 200.0f;
struct FreeCam {
    float x = 0, y = 0, z = 0, heading = 0, pitch = 0;  // radians
    // forward/side/up -1..1, turn/tilt radians, seconds, fast: Shift held
    void Step(float forward, float side, float up, float turn, float tilt, float seconds, bool fast, float ox, float oy, float oz) {
        heading += turn;
        pitch = std::clamp(pitch + tilt, -1.4f, 1.4f);
        float speed = (fast ? 40.0f : 12.0f) * std::clamp(seconds, 0.0f, 0.1f);
        float fx = -std::sin(heading) * std::cos(pitch), fy = std::cos(heading) * std::cos(pitch), fz = std::sin(pitch);
        float rx = std::cos(heading), ry = std::sin(heading);
        x += (fx * forward + rx * side) * speed;
        y += (fy * forward + ry * side) * speed;
        z += (fz * forward + up) * speed;
        float dx = x - ox, dy = y - oy, dz = z - oz, d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d > kFreeCamRange) {
            float k = kFreeCamRange / d;
            x = ox + dx * k, y = oy + dy * k, z = oz + dz * k;
        }
    }
    void LookAt(float& lx, float& ly, float& lz) const {
        lx = x - std::sin(heading) * std::cos(pitch) * 5.0f;
        ly = y + std::cos(heading) * std::cos(pitch) * 5.0f;
        lz = z + std::sin(pitch) * 5.0f;
    }
};

// ---------------------------------------------------------------- keys

// A key given to one action of the keys page (F9 or the launcher): the action that had it takes the old one, Delete
// leaves the action without a key, F9 and Windows' own keys are refused. False: refused. VK_* as numbers: no windows.h.
inline bool Reassign(std::vector<int*> keys, size_t index, int vk) {
    constexpr int kDelete = 0x2E, kF9 = 0x78, kAlt = 0x12, kLAlt = 0xA4, kRAlt = 0xA5, kLWin = 0x5B, kRWin = 0x5C;
    if (index >= keys.size() || vk == kF9 || vk == kAlt || vk == kLAlt || vk == kRAlt || vk == kLWin || vk == kRWin) return false;
    if (vk == kDelete) vk = 0;
    for (size_t i = 0; i < keys.size(); ++i)
        if (vk && i != index && *keys[i] == vk) *keys[i] = *keys[index];
    *keys[index] = vk;
    return true;
}

}  // namespace coop::freeroam
