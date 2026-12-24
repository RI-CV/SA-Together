// The personal vehicles (PersonalCars.h). The one that is out is a mission car to the engine (it neither goes with the
// traffic nor comes into a save: CPools::Save writes people and objects only) and is networked as any car. The others
// learn from G_PERSONAL_CAR which one it is: its plate, its mark on the map and who takes it along on leaving.
#include "entities/personal-car/PersonalCars.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

#include "common/api/protocol/Protocol.h"
#include "common/lib/ini/Ini.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/car-parts/CarParts.h"
#include "entities/freeroam/FreeroamRules.h"
#include "entities/mission/Mission.h"
#include "entities/player/Players.h"
#include "entities/vehicle/Vehicles.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Script.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"

namespace coop::cars {

namespace {
using namespace game;
using game::script::Cmd;

constexpr size_t kRecordSize = 0x40;  // CStoredCar, what a safe house's garage keeps of a car
constexpr uint8_t kByRandom = 1, kByMission = 2;

struct Slot {
    bool used = false, destroyed = false;
    std::array<uint8_t, kRecordSize> record{};
    std::string plate;
    float health = 1000.0f;
    VehicleLook look;  // its damage, its tyres and its parts' adjustments: the record has none
    uint16_t Model() const { return Ref<uint16_t>((uintptr_t)record.data() + 0x12); }
};
Slot g_slots[kSlots];
bool g_loaded = false, g_dirty = false;
uint64_t g_savedMs = 0;

int g_out = -1, g_handle = -1;  // the slot that is out, and its car
bool g_wantAway = false;
int g_underWater = 0;  // seconds in a row
uint64_t g_lookMs = 0;

// what is coming out: a slot's car, or a model of the free spawner (its model loads in the background)
struct Coming {
    int slot = -1, model = -1;
    uint64_t until = 0;
    bool there = false;  // at this spot (a world loaded anew), not on the nearest street
    CVector pos;
    float heading = 0.0f;
    bool drive = false;
    int evict = -1;  // the free spawner: our oldest car of it to go first (over freeroam::kVehicleCap)
};
Coming g_coming;
Coming g_back;       // the car that was out when a partner's world began to load anew
// The free spawner's cars (the Freeroam mode's menu and the F5 window): three at most, the oldest nobody sits in goes for
// a fourth, one each 4 s (2.0.4 kept one; the pool is small, the others' copies and the traffic share it)
freeroam::SpawnLedger g_spawnLedger;

// Where aircraft come out: on the runways, along them, with 400 m and more ahead. Measured in the game (flat ground within
// 18 m, nothing in the way within 24 m)
struct Spot {
    float x, y, z, heading;  // degrees, 0 is north and 90 west
};
struct Airport {
    const char* log;
    Spot spots[5];
};
constexpr Airport kAirports[] = {
    {"Los Santos",
     {{1480, -2494, 12.5f, 270}, {1480, -2594, 12.5f, 270}, {1560, -2494, 12.5f, 270}, {1560, -2594, 12.5f, 270}, {1640, -2494, 12.5f, 270}}},
    {"San Fierro",
     {{-1590, -97, 13.1f, 315}, {-1540, -47, 13.1f, 315}, {-1490, 3, 13.1f, 315}, {-1440, 53, 13.1f, 315}, {-1390, 103, 13.1f, 315}}},
    {"Las Venturas",
     {{1478, 1250, 9.8f, 0}, {1387, 1330, 9.8f, 0}, {1478, 1330, 9.8f, 0}, {1387, 1410, 9.8f, 0}, {1478, 1410, 9.8f, 0}}},
    {"Verdant Meadows",
     {{340, 2502, 15.5f, 90}, {280, 2502, 15.5f, 90}, {220, 2502, 15.5f, 90}, {160, 2502, 15.5f, 90}, {100, 2502, 15.5f, 90}}},
};
const char* AirportName(int i) {
    switch (i) {
        case 0: return TR("аэропорт Лос-Сантоса", "Los Santos airport");
        case 1: return TR("аэропорт Сан-Фиерро", "San Fierro airport");
        case 2: return TR("аэропорт Лас-Вентураса", "Las Venturas airport");
        default: return TR("аэродром Вердант-Медоус", "Verdant Meadows airfield");
    }
}

// Helicopters: the helipads of the map, the middle of each H (measured in the game from above: the models' places are some
// metres off it). Any keeps one landed on its middle, and one comes out on the middle of the nearest. Las Venturas has none
// on the ground: the place at its airport where the game parks its Leviathan stands for one.
constexpr float kPadRadius = 6.0f;  // landed this near its middle (the ring of its sign)
// One table for both: where a helicopter is kept is where one comes out, its sign and its mark on the map
struct Pad {
    const char* log;
    Spot spot;
    bool roof;  // reached by its marker in the street (kRoofs), whose own H is its mark on the map
};
constexpr Pad kPads[] = {
    {"Los Santos airport", {1765.0f, -2286.3f, 25.93f, 0}, false},
    {"San Fierro airport", {-1224.5f, -10.9f, 13.15f, 45}, false},
    {"Bayside marina", {-2228.0f, 2326.4f, 6.55f, 0}, false},
    {"Verdant Meadows", {364.4f, 2537.0f, 15.51f, 0}, false},
    {"Las Venturas airport", {1287.0f, 1450.0f, 9.81f, 270}, false},
    {"Los Santos library tower", {1544.4f, -1353.4f, 328.47f, 90}, true},
    {"Las Venturas tower", {2093.4f, 2415.4f, 73.58f, 0}, true},
    {"K.A.C.C.", {2618.1f, 2721.5f, 35.54f, 0}, true},
};
const char* PadName(int i) {
    switch (i) {
        case 0: return TR("вертолётная площадка аэропорта Лос-Сантоса", "Los Santos airport helipad");
        case 1: return TR("вертолётная площадка аэропорта Сан-Фиерро", "San Fierro airport helipad");
        case 2: return TR("вертолётная площадка Бэйсайда", "Bayside helipad");
        case 3: return TR("вертолётная площадка Вердант-Медоус", "Verdant Meadows helipad");
        case 4: return TR("вертолётная площадка аэропорта Лас-Вентураса", "Las Venturas airport helipad");
        case 5: return TR("вертолётная площадка на башне в центре Лос-Сантоса", "helipad on the tower of downtown Los Santos");
        case 6: return TR("вертолётная площадка на башне Лас-Вентураса", "helipad on the Las Venturas tower");
        default: return TR("вертолётная площадка K.A.C.C.", "K.A.C.C. helipad");
    }
}

// The helipads on roofs no stairs reach: a marker by the H (at a corner of its square, clear of the rotor) and one in the
// street below (measured: open ground at the building's foot); either takes the player to the other through a fade to
// black. Heading: where the player faces on coming out
struct RoofLink {
    Spot roof, street;
};
constexpr RoofLink kRoofs[] = {
    {{1538.0f, -1359.8f, 328.47f, 180}, {1538.4f, -1310.6f, 15.0f, 0}},   // the tower of downtown Los Santos, its street north
    {{2085.9f, 2407.9f, 73.58f, 180}, {2093.4f, 2445.4f, 9.8f, 0}},       // Las Venturas, the foot of its tower north
    {{2610.6f, 2714.0f, 35.54f, 180}, {2589.1f, 2729.3f, 9.8f, 90}},      // K.A.C.C., the car park by its offices
};
constexpr float kLinkRadius = 1.3f;
struct Hop {
    int stage = 0;  // 1 going dark, 2 there, waiting for the world
    uint64_t at = 0;
    Spot to{};
};
Hop g_hop;
bool g_hopArmed = true;  // our player left the marker it came out at

// Before the hangars of Los Santos and San Fierro, whose doors are painted on: a ground of their own, the one of each row
// with the clearest way out onto the runway (measured: flat, nothing in the way). An aircraft left there is kept
struct Zone {
    const char* log;
    float x, y, z, halfX, halfY;
};
constexpr Zone kZones[] = {
    {"Los Santos", 1754.2f, -2620, 12.55f, 30, 19},
    {"San Fierro", -1272.1f, -614.3f, 13.15f, 30, 19},
};
constexpr float kVerdantHangar[3] = {405, 2455, 15.5f};  // dhangar, for its mark

// An aircraft called from afar: the game keeps no ground so far away, it is made once our player is near
struct Waiting {
    int slot = -1, place = 0;
    bool pad = false;  // place is a helipad, not an airport
    bool told = false;
    uint64_t lookMs = 0;
    const Spot* Spots() const { return pad ? &kPads[place].spot : kAirports[place].spots; }
    int Count() const { return pad ? 1 : (int)std::size(kAirports[0].spots); }
    const char* Name() const { return pad ? PadName(place) : AirportName(place); }
    const char* Log() const { return pad ? kPads[place].log : kAirports[place].log; }
};
Waiting g_wait;

// the workshop's orders, done in the game's step
int g_paint[2] = {-1, -1};
bool g_repair = false;
uint64_t g_padMs = 0, g_padSince = 0;
int g_landedAsk = -1;    // the aircraft the question was asked for as it landed: once until it leaves
bool g_openWindow = false;  // ours landed: the F5 window, with its buttons
bool g_drove = false;  // our player drove the one that is out: until then it stays where it came out

int g_lastDriven = -1;  // the car our player drove last
int g_offered = -1;     // the one behind the garage door
uint64_t g_offeredMs = 0;
int g_accept = -1;  // the slot it goes into
std::string g_acceptPlate;
void (*g_declined)(int) = nullptr;

struct Theirs {
    std::string owner;  // its player's nickname
    uint16_t netId = 0;
    Kind kind = KIND_CAR;
    std::string plate;
    CVector pos;
    bool driven = false;  // its player sits in it: that player's own mark is there
    int plateOn = -1;     // the copy that has the plate
};
std::map<uint8_t, Theirs> g_theirs;

struct Sent {
    bool on = false;
    uint16_t netId = 0;
    std::string plate;
    CVector pos;
    bool driven = false;
    uint64_t ms = 0;
};
Sent g_sent;

// The personal vehicle of a player who left stays: open to all, nobody's personal one. That player back, it is locked,
// emptied and gone in 30 s, unless the host allows any vehicle (the free spawner). Known in every game by its net id;
// the game that runs it says so (G_ORPHAN_CAR)
struct Orphan {
    std::string owner, plate;
    Kind kind = KIND_CAR;
    int plateOn = -1;
    uint64_t backMs = 0;  // its player came back
    uint64_t ms = 0;      // learnt: its copy may still be on its way here
    bool ours = false;    // this game runs it: known by its handle here too (plateOn)
};
std::map<uint16_t, Orphan> g_orphans;
struct Candidate {  // kept here as its player left: ours to announce once networked again under our own id
    int handle = -1;
    Orphan what;
    uint64_t ms = 0;
};
std::vector<Candidate> g_candidates;
uint64_t g_orphanMs = 0;
constexpr uint64_t kOrphanGoesMs = 30000;

std::wstring FilePath() { return Cfg().coopDir + L"vehicles.ini"; }

std::string Hex(const uint8_t* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += Format("%02x", p[i]);
    return s;
}
bool Unhex(const std::string& s, uint8_t* p, size_t n) {
    if (s.size() != n * 2 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c); })) return false;
    for (size_t i = 0; i < n; ++i) p[i] = (uint8_t)std::stoi(s.substr(i * 2, 2), nullptr, 16);
    return true;
}

Kind KindOf(int model) {
    if (model == 539) return KIND_CAR;  // the Vortex: a plane to the game, a hovercraft to its driver
    void* mi = IsVehicleModel(model) ? ModelInfoOf(model) : nullptr;
    switch (mi ? Field<int32_t>(mi, 0x3C) : VEHICLE_TYPE_AUTOMOBILE) {  // CVehicleModelInfo::m_nVehicleType
        case VEHICLE_TYPE_HELI: case VEHICLE_TYPE_FHELI: return KIND_HELI;
        case VEHICLE_TYPE_PLANE: case VEHICLE_TYPE_FPLANE: return KIND_PLANE;
        case VEHICLE_TYPE_BOAT: return KIND_BOAT;
        case VEHICLE_TYPE_BIKE: case VEHICLE_TYPE_BMX: return KIND_BIKE;
        default: return KIND_CAR;
    }
}

std::string NameOf(int model) {
    void* mi = IsVehicleModel(model) ? ModelInfoOf(model) : nullptr;
    if (!mi) return Format("#%d", model);
    char key[9] = {};
    memcpy(key, (const char*)mi + 0x32, 8);                                      // CVehicleModelInfo::m_szGameName
    const char* text = CallMethod<0x6A0050, const char*>((void*)0xC1B340, key);  // CText::Get
    std::string s;
    for (const char* c = text; c && *c; ++c)
        if (*c < 32 || *c > 126) return key;  // a translation's own font codes
        else s += *c;
    return s.empty() ? std::string(key) : s;
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    Ini ini;
    if (!ini.Load(FilePath())) return;
    for (int i = 0; i < kSlots; ++i) {
        std::string sec = Format("vehicle%d", i + 1);
        Slot s;
        if (!Unhex(ini.Get(sec, "record"), s.record.data(), kRecordSize)) continue;
        s.used = true;
        s.destroyed = ini.GetBool(sec, "destroyed");
        s.plate = CleanPlate(ini.Get(sec, "plate"));
        s.health = std::clamp(ini.GetFloat(sec, "health", 1000.0f), 0.0f, 10000.0f);
        if (!Unhex(ini.Get(sec, "damage"), s.look.damage, sizeof(s.look.damage))) memset(s.look.damage, 0, sizeof(s.look.damage));
        if (!Unhex(ini.Get(sec, "tyres"), s.look.bikeTyres, 2)) memset(s.look.bikeTyres, 0, 2);
        int16_t parts[carparts::kCarParts];
        memcpy(parts, s.record.data() + 0x14, sizeof(parts));
        s.look.adjusted = carparts::AdjustedFrom(ini.Get(sec, "adjusted"), s.Model(), parts);
        s.look.dirt = (int8_t)std::clamp(ini.GetInt(sec, "dirt", -1), -1, freeroam::kMaxDirt);
        g_slots[i] = s;
    }
    // the first version kept an aircraft in any place
    for (int i = 0; i < kCarSlots; ++i)
        for (int k = kCarSlots; k < kSlots && g_slots[i].used && IsAircraft(KindOf(g_slots[i].Model())); ++k)
            if (!g_slots[k].used) g_slots[k] = std::exchange(g_slots[i], Slot()), g_dirty = true;
}

void Save() {
    g_dirty = false;
    g_savedMs = NowMs();
    Ini ini;
    ini.Load(FilePath());
    for (int i = 0; i < kSlots; ++i) {
        const Slot& s = g_slots[i];
        std::string sec = Format("vehicle%d", i + 1);
        if (!s.used) {  // no record: an empty place (Load)
            if (!ini.Get(sec, "record").empty()) ini.Set(sec, "record", "");
            continue;
        }
        ini.SetInt(sec, "model", s.Model());  // for whoever reads the file: the record has it
        ini.Set(sec, "plate", s.plate);
        ini.SetInt(sec, "destroyed", s.destroyed);
        ini.Set(sec, "health", Format("%.0f", s.health));
        ini.Set(sec, "record", Hex(s.record.data(), kRecordSize));
        ini.Set(sec, "damage", Hex(s.look.damage, sizeof(s.look.damage)));
        ini.Set(sec, "tyres", Hex(s.look.bikeTyres, 2));
        std::string adjusted = carparts::AdjustedText(s.Model(), s.look.adjusted);
        if (!adjusted.empty() || !ini.Get(sec, "adjusted").empty()) ini.Set(sec, "adjusted", adjusted);
        ini.SetInt(sec, "dirt", s.look.dirt);
    }
    if (!ini.Save(FilePath())) LOGW("Personal vehicles: vehicles.ini could not be written");
}

CVehicle* OutCar() { return g_out >= 0 ? GetVehicle(g_handle) : nullptr; }

bool Occupied(CVehicle* v) {
    if (v->Driver()) return true;
    for (int i = 0; i < 8; ++i)
        if (v->Passengers()[i]) return true;
    return false;
}

void SetCreatedBy(CVehicle* v, uint8_t by) {
    if (v->CreatedBy() != by) CallMethod<0x6D5D70>(v, (int)by);  // CVehicle::SetVehicleCreatedBy: the traffic's counters
}

// A plate on a car that stands already: the texture its plates are drawn with (CVehicle::m_pCustomCarPlate) made anew, as
// CVehicle::CustomCarPlate_TextureCreate does for a new one. A model with no plates (m_pPlateMaterial) has none.
void SetPlate(CVehicle* v, const std::string& plate) {
    void* mi = ModelInfoOf(v->ModelIndex());
    if (!mi || !Field<void*>(mi, 0x24)) return;
    char text[9] = "        ";
    size_t n = std::min<size_t>(plate.size(), 8);
    memcpy(text + (8 - n) / 2, plate.data(), n);
    void* made = Call<0x6FDEA0, void*>((char*)text, 2);  // CCustomCarPlateMgr::CreatePlateTexture, Los Santos' design
    if (!made) return;
    CallMethod<0x6D1150>(v);  // CVehicle::CustomCarPlate_TextureDestroy
    Field<void*>(v, 0x588) = made;
}

void Capture(CVehicle* v, Slot& s) {
    std::array<uint8_t, kRecordSize> rec{};
    CallMethod<0x449760>(rec.data(), v);  // CStoredCar::StoreCar
    memset(rec.data(), 0, 12);            // where it stands is not part of it
    memset(rec.data() + 0x3C, 0, 3);
    rec[0x10] &= (uint8_t)~8u;  // collision-proof: as another player's copy only (Vehicles::ApplyMirror)
    VehicleLook look = LookOf(v);
    float health = v->Health();
    if (rec == s.record && !memcmp(look.damage, s.look.damage, sizeof(look.damage)) &&
        !memcmp(look.bikeTyres, s.look.bikeTyres, 2) && look.adjusted == s.look.adjusted && look.dirt == s.look.dirt && std::fabs(health - s.health) < 1.0f)
        return;
    s.record = rec, s.look = look, s.health = health;
    g_dirty = true;
}

void Delete(int handle) {
    CVehicle* v = GetVehicle(handle);
    if (!v) return;
    StopEntering(v);
    Cmd(0x00A6).I(handle).Run();  // DELETE_CAR: the vehicle sync tells the other games
}

// into its slot as it is now
void Away() {
    if (CVehicle* v = OutCar()) {
        Capture(v, g_slots[g_out]);
        LOGI("Personal vehicle %d (model %d) put away, health %.0f", g_out + 1, (int)v->ModelIndex(), v->Health());
        Delete(g_handle);
    }
    g_out = g_handle = -1;
    Save();
}

// Missions that put the player into a vehicle or a place of their own: aircraft, boats, trains, toys, races, schools,
// turrets, fights indoors, the games of skill. A car called there stands in the script's way, or takes the player out of
// what the script has them in, and the mission cannot be finished any more. The rest of the story goes with it.
const char* const kDangerous[] = {
    "INTRO",                                             // the prologue
    "DUAL", "SHTR", "GRAV", "OTB", "POOL2", "LOWR",      // the arcade machines, betting, pool, the lowriders' dance
    "SWEET6", "CESAR1", "CPRACE", "BCESAR4",             // Cesar Vialpando, the races
    "RYDER3", "SMOKE3", "DRUGS1", "DRUGS4",              // Catalyst, Wrong Side of the Tracks, Just Business, Reuniting
    "MUSIC1", "MUSIC2",                                  // the beach's dance, Madd Dogg's mansion
    "WUZI2", "WUZI5", "SYN5", "STEAL4",                  // Amphibious Assault, Da Nang Thang, Pier 69, Customs Fast Track
    "ZERO1", "ZERO2", "ZERO4", "ZERO5",                  // Zero's toys
    "DSKOOL", "BSKOOL", "BOAT", "DESERT5",               // the schools
    "TORENO1", "DESERT6", "DESERT9", "MAF4", "DES10",    // Monster, N.O.E., Stowaway, Black Project, Green Goo
    "CASINO9", "CASIN10", "HEIST2", "HEIST5", "HEIST9",  // Freefall, Saint Mark's Bistro, the heist's flights
    "MANSIO1", "MANSIO2", "MANSON5",                     // A Home in the Hills, Vertical Bird, Cut Throat Business
    "FINALEA", "FINALEB", "FINALEC",                     // End of the Line
    "SHRANGE", "GYMLS", "GYMSF", "GYMLV", "QUARRY", "FREIGHT", "BLOOD", "KICKSTA", "TRIA", "MTBIKER", "STUNT",
};
bool Dangerous(const std::string& mission) {
    for (const char* name : kDangerous)
        if (!_stricmp(mission.c_str(), name)) return true;
    return false;
}
bool DangerousNow() {
    void* own = RunningMission();
    const char* name = own ? Field<char[8]>(own, 0x08) : "";
    return Dangerous(std::string(name, strnlen(name, 8))) || (Net().Online() && !Net().IsHost() && Dangerous(HostMissionName())) ||
           ContestActivity();
}

bool Hindered(CPlayerPed* me) {
    return me->Health() <= 0.0f || me->AttachedTo() || Ref<uint8_t>(0xB5F851) /* a cutscene */ || cam::WideScreenOn() ||
           GetPad(0)->DisablePlayerControls || Ref<uint8_t>(0xA444A8) /* CTheScripts::bMiniGameInProgress */;
}

// `driveIn`: the free spawner's vehicle, which may come into an interior made to be driven in (freeroam::kVehicleZones)
bool MayCall(std::string& error, bool& quiet, bool driveIn = false) {
    quiet = false;
    CPlayerPed* me = core::IsPlayerReady() ? FindPlayerPed(0) : nullptr;
    if (!me) return false;
    if (DangerousNow()) {
        error = TR("В этой миссии нельзя вызвать свой транспорт", "You cannot call your vehicle in this mission");
        ui::TheChat().AddError(error);
        quiet = true;
        return false;
    }
    CVector at = me->GetPosition();
    if (me->AreaCode() != 0 && !(driveIn && freeroam::VehicleInterior(me->AreaCode(), at.x, at.y))) {
        error = TR("Сначала выйдите из здания.", "Leave the building first.");
        return false;
    }
    if (Hindered(me)) {
        error = TR("Сейчас транспорт вызвать нельзя.", "You cannot call a vehicle right now.");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- where it comes out
bool Free(const CVector& p, float half) {  // no car and nobody there (IS_AREA_OCCUPIED: cars, people)
    return !Cmd(0x0339).F(p.x - half).F(p.y - half).F(p.z - 0.5f).F(p.x + half).F(p.y + half).F(p.z + 3.0f).I(0).I(1).I(1).I(0).I(0).Run();
}
bool FreeOfCars(const CVector& p, float half) {
    return !Cmd(0x0339).F(p.x - half).F(p.y - half).F(p.z - 0.5f).F(p.x + half).F(p.y + half).F(p.z + 3.0f).I(0).I(1).I(0).I(0).I(0).Run();
}
float WaterAt(float x, float y) {
    float z = -1000.0f;
    Cmd(0x092E).F(x).F(y).I(1).Out(&z).Run();  // GET_WATER_HEIGHT_AT_COORDS, without the waves: -1000 for none
    return z;
}
bool GroundAt(const CVector& p, float& z) {
    bool found = false;
    z = Call<0x5696C0, float>(p.x, p.y, p.z + 2.0f, &found, (CEntity**)nullptr);  // CWorld::FindGroundZFor3DCoord
    return found;
}

// the nearest street: its nodes from the closest on, on the right-hand side of the road where there is room for it
bool OnStreet(const CVector& me, float radius, CVector& pos, float& heading) {
    for (int n = 1; n <= 24; ++n) {
        CVector at;
        float deg = 0.0f;
        // GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING
        Cmd(0x06F8).F(me.x).F(me.y).F(me.z).I(n).Out(&at.x).Out(&at.y).Out(&at.z).Out(&deg).Run();
        float d = (at - me).Length(), z = 0.0f;
        if (d > 250.0f || (at.x == 0.0f && at.y == 0.0f)) return false;
        if (d < radius + 2.0f || !GroundAt(at, z) || std::fabs(z - at.z) > 3.0f || WaterAt(at.x, at.y) > z + 0.3f) continue;
        at.z = z;
        float h = deg / 57.29578f, side = 0.0f;
        CVector right = at + CVector{std::cos(h) * 2.5f, std::sin(h) * 2.5f, 0.0f};
        if (GroundAt(right, side) && std::fabs(side - z) < 0.25f && Free(right, radius * 0.6f)) pos = right, pos.z = side;
        else if (Free(at, radius * 0.6f)) pos = at;
        else continue;
        heading = h;
        return true;
    }
    return false;
}

bool OnWater(const CVector& me, CVector& pos, float& heading) {
    for (float d = 12.0f; d <= 200.0f; d += 8.0f)
        for (int i = 0; i < 16; ++i) {
            float a = (float)i * 0.3927f;
            CVector p = me + CVector{std::cos(a) * d, std::sin(a) * d, 0.0f};
            float w = WaterAt(p.x, p.y), z = 0.0f;
            if (w < -900.0f || std::fabs(w - me.z) > 40.0f) continue;
            p.z = w;
            if ((GroundAt(p, z) && z > w - 2.0f) || !Free(p, 5.0f)) continue;  // too shallow, or a quay over it
            pos = p, heading = a - 1.5708f;                                    // away from the shore
            return true;
        }
    return false;
}

// The game's own rule for the stars it gives in a city the story has not opened (0x4417F0): the stat and its two lists of
// rectangles, San Fierro's side and Las Venturas' with the desert
bool Locked(const CVector& p) {
    float cities = Call<0x558E40, float>((uint16_t)181);  // CStats::GetStatValue(STAT_CITY_UNLOCKED)
    return (cities <= 1.0f && Call<0x4416E0, bool>((void*)0x8A5EC8, 10, p)) || (cities <= 0.0f && Call<0x4416E0, bool>((void*)0x8A5E58, 9, p));
}
int NearestAirport(const CVector& me) {
    int best = 0;  // Los Santos is open from the start
    float bestD = 1e9f;
    for (int i = 0; i < (int)std::size(kAirports); ++i) {
        const Spot& s = kAirports[i].spots[0];
        float d = std::hypot(s.x - me.x, s.y - me.y);
        if (d < bestD && !Locked({s.x, s.y, s.z})) best = i, bestD = d;
    }
    return best;
}
int NearestPad(const CVector& me) {
    int best = 0;
    float bestD = 1e9f;
    for (int i = 0; i < (int)std::size(kPads); ++i) {
        const Spot& s = kPads[i].spot;
        float d = std::hypot(s.x - me.x, s.y - me.y);
        if (d < bestD && !Locked({s.x, s.y, s.z})) best = i, bestD = d;
    }
    return best;
}

// where an aircraft is kept without a door: a helicopter on any helipad, either before the two hangars
bool InZone(const Zone& z, const CVector& p) {
    return std::fabs(p.x - z.x) <= z.halfX && std::fabs(p.y - z.y) <= z.halfY && std::fabs(p.z - z.z) < 6.0f;
}
bool OnPad(const CVector& p) {
    for (const Pad& pad : kPads)
        if (std::hypot(p.x - pad.spot.x, p.y - pad.spot.y) < kPadRadius && std::fabs(p.z - pad.spot.z) < 5.0f) return true;
    return false;
}
bool KeptAt(CVehicle* v) {
    CVector p = v->GetPosition();
    for (const Zone& z : kZones)
        if (InZone(z, p)) return true;
    return KindOf(v->ModelIndex()) == KIND_HELI && OnPad(p);
}

// the two hangars with a door (44 Las Venturas airport, 45 Verdant Meadows)
template <class F>
void ForHangars(F&& f) {
    for (int i = 0; i < 50 && i < Ref<int32_t>(0x96C024); ++i) {  // CGarages::NumGarages
        void* g = (void*)(0x96C048 + (uintptr_t)i * 0xD8);         // CGarages::aGarages
        uint8_t type = Field<uint8_t>(g, 0x4C);                    // CGarage::m_nType
        if (type == 44 || type == 45) f(g, type);
    }
}
bool InHangar(const CVector& p) {
    bool in = false;
    ForHangars([&](void* g, uint8_t) { in = in || CallMethod<0x448740, bool>(g, p); });  // CGarage::IsPointInsideGarage
    return in;
}
// the middle of a hangar's floor: its box's corners (m_fLeftCoord, m_fRightCoord, m_fFrontCoord, m_fBackCoord)
CVector HangarMiddle(void* g) {
    return {(Field<float>(g, 0x28) + Field<float>(g, 0x2C)) * 0.5f, (Field<float>(g, 0x30) + Field<float>(g, 0x34)) * 0.5f,
            Field<CVector>(g, 0).z};
}

// the workshop: the two zones and the two hangars with a door; for a helicopter, any helipad too
bool AtWorkshop(const CVector& p, bool heli) {
    for (const Zone& z : kZones)
        if (InZone(z, p)) return true;
    return InHangar(p) || (heli && OnPad(p));
}

// next to the player, for the free spawner (as Players::VehicleBeside, by the vehicle's size)
bool Beside(CPlayerPed* me, float radius, CVector& pos, float& heading) {
    CVector from = me->GetPosition();
    bool riding = me->InVehicle() && me->Vehicle();
    float h = riding ? me->Vehicle()->GetHeading() : me->CurrentRotation();
    float away = radius + (riding ? 4.0f : 2.0f);
    for (float turn : {1.5708f, 0.0f, 3.1416f, -1.5708f}) {  // ahead, right, left, behind
        CVector p = from + CVector{std::cos(h + turn) * away, std::sin(h + turn) * away, 0.0f};
        float z = 0.0f;
        if (!GroundAt(p, z) || std::fabs(z - (from.z - 1.0f)) > 2.0f) continue;
        p.z = z;
        CVector eye = from, over = p + CVector{0, 0, 1.2f};
        // CWorld::GetIsLineOfSightClear: no wall and no post between
        if (!Call<0x56A490, bool>(&eye, &over, true, false, false, true, false, true, false) || !Free(p, radius * 0.6f)) continue;
        pos = p, heading = h;
        return true;
    }
    return false;
}

float RadiusOf(int model) {  // once its model is in memory
    void* mi = ModelInfoOf(model);
    void* col = mi ? Field<void*>(mi, 0x14) : nullptr;                     // CBaseModelInfo::m_pColModel
    return col ? std::clamp(Field<float>(col, 0x24), 1.0f, 25.0f) : 3.0f;  // its bounding sphere
}

// ---------------------------------------------------------------- coming out
// the parts a record names that this game lacks (a mod taken out since) would crash the streamer
void DropUnknownParts(uint8_t* rec) {
    for (int i = 0; i < 15; ++i)
        if (int16_t& part = Ref<int16_t>((uintptr_t)rec + 0x14 + (uintptr_t)i * 2); part != -1 && !IsValidModel(part)) part = -1;
    if (int8_t& paint = Ref<int8_t>((uintptr_t)rec + 0x3A); paint < -1 || paint > 3) paint = -1;
}

CVehicle* Restore(const Slot& s, const CVector& pos, float heading) {
    auto rec = s.record;
    DropUnknownParts(rec.data());
    Ref<CVector>((uintptr_t)rec.data()) = pos + CVector{0, 0, 1.0f};
    rec[0x3C] = (uint8_t)(int8_t)(-std::sin(heading) * 100.0f);  // its forward, in hundredths
    rec[0x3D] = (uint8_t)(int8_t)(std::cos(heading) * 100.0f);
    rec[0x3E] = 0;
    uint8_t* info = StreamingInfoOf(s.Model());
    bool kept = info && (info[6] & 8);
    auto* v = CallMethod<0x447E40, CVehicle*>(rec.data());  // CStoredCar::RestoreCar: null while a part of it loads
    if (info && !kept) info[6] &= (uint8_t)~8u;             // it asks for the model to be kept in memory for good
    if (v) WorldAdd(v);
    return v;
}

// The game puts a motorbike on the highest surface up to 5 m over the place it is given: under a low bridge or a roof it
// stood on top of that. Back down to the ground that was chosen
void KeepUnderRoof(CVehicle* v, const CVector& ground) {
    void* mi = ModelInfoOf(v->ModelIndex());
    void* col = mi ? Field<void*>(mi, 0x14) : nullptr;  // CBaseModelInfo::m_pColModel
    CMatrix* m = v->Matrix();
    if (!col || !m) return;
    float z = ground.z - Field<float>(col, 0x08) + 0.1f;  // its bounding box's lowest point
    if (m->pos.z > z + 1.5f) m->pos.z = z;
}

void Arrive(CVehicle* v, const Slot& s, const CVector& pos, float heading) {
    int h = GetVehicleRef(v);
    if (KindOf(s.Model()) != KIND_BOAT) {
        Cmd(0x00AB).I(h).F(pos.x).F(pos.y).F(pos.z).Run();  // SET_CAR_COORDINATES: onto its wheels
        KeepUnderRoof(v, pos);
    }
    Cmd(0x0175).I(h).F(heading * 57.29578f).Run();  // SET_CAR_HEADING
    SetCreatedBy(v, kByMission);
    v->Health() = std::max(s.health, 300.0f);  // under 250 it burns and blows up as it comes
    carparts::Show(v, s.look.adjusted);
    ShowDamage(v, s.look);
    ShowDirt(v, s.look.dirt);
    SetPlate(v, s.plate);
}

void Fail(const char* text) {
    bool again = g_coming.slot >= 0 && g_coming.slot == g_wait.slot;  // at an airport: StepWaiting tries once more
    g_coming = {};
    if (again) return;
    ui::TheChat().AddError(text);
}

void StepComing() {
    if (g_coming.slot < 0 && g_coming.model < 0) return;
    CPlayerPed* me = FindPlayerPed(0);
    int model = g_coming.slot >= 0 ? g_slots[g_coming.slot].Model() : g_coming.model;
    if (NowMs() > g_coming.until)
        return Fail(TR("Транспорт не удалось доставить. Попробуйте ещё раз.", "The vehicle could not come. Try again."));
    if (!IsModelLoaded(model)) return RequestModel(model);
    if (!HasRoom(VehiclePool(), kKeepVehicles, "vehicle")) return;  // in a moment, or the time is up
    CVector pos = g_coming.pos;
    float heading = g_coming.heading;
    if (!g_coming.there) {
        float radius = RadiusOf(model);
        bool boat = KindOf(model) == KIND_BOAT;
        CVector from = me->GetPosition();
        bool inside = me->AreaCode() != 0;  // a stadium: no street, no water there, only beside the player
        bool found = inside ? !boat && g_coming.model >= 0 && Beside(me, radius, pos, heading)
                            : boat ? OnWater(from, pos, heading)
                                   : (g_coming.model >= 0 && Beside(me, radius, pos, heading)) || OnStreet(from, radius, pos, heading);
        if (!found && inside)
            return Fail(TR("Рядом нет места для транспорта.", "There is no room for the vehicle beside you."));
        if (!found)
            return Fail(boat ? TR("Рядом нет воды.", "There is no water nearby.") : TR("Рядом нет свободной улицы.", "There is no free street nearby."));
    }
    if (g_coming.model >= 0) {
        if (g_coming.evict >= 0) {
            if (CVehicle* last = GetVehicle(g_coming.evict); last && !Occupied(last)) Delete(g_coming.evict);
            g_spawnLedger.Evicted(g_coming.evict);
        }
        int spawned = -1;
        Cmd(0x00A5).I(model).F(pos.x).F(pos.y).F(pos.z).Out(&spawned).Run();  // CREATE_CAR
        if (CVehicle* v = GetVehicle(spawned)) {
            // CREATE_CAR makes it of the outside world (area 0): inside a stadium only its shadow is drawn
            if (me->AreaCode() != 0) v->AreaCode() = me->AreaCode();
            if (KindOf(model) != KIND_BOAT) KeepUnderRoof(v, pos);
            Cmd(0x0175).I(spawned).F(heading * 57.29578f).Run();  // SET_CAR_HEADING
            Cmd(0x01C3).I(spawned).Run();                         // MARK_CAR_AS_NO_LONGER_NEEDED: an ordinary one
            g_spawnLedger.Add(spawned, NowMs());
            LOGI("Free spawner: model %d at %.0f %.0f %.0f (%u of ours)", model, pos.x, pos.y, pos.z, (unsigned)g_spawnLedger.handles.size());
        }
        MarkModelNotNeeded(model);
        g_coming = {};
        return;
    }
    if (CVehicle* v = OutCar(); v && Occupied(v)) return Fail(TR("В вашем транспорте кто-то сидит.", "Someone is in your vehicle."));
    const Slot& s = g_slots[g_coming.slot];
    CVehicle* v = Restore(s, pos, heading);
    if (!v) return;  // a part is still loading
    if (g_out >= 0) Away();  // the one that was out goes back by itself
    Arrive(v, s, pos, heading);
    MarkModelNotNeeded(model);
    g_out = g_coming.slot, g_handle = GetVehicleRef(v), g_underWater = 0;
    g_drove = false;
    if (g_wait.slot == g_out) g_wait = {};
    if (g_coming.drive && !me->InVehicle()) Cmd(0x036A).I(GetPedRef(me)).I(g_handle).Run();  // WARP_CHAR_INTO_CAR
    Vehicles::Instance().EnsureNetworked(v);
    LOGI("Personal vehicle %d (model %d, plate \"%s\") out at %.1f %.1f %.1f, %.0f m away", g_out + 1, model, s.plate.c_str(), pos.x,
         pos.y, pos.z, (pos - me->GetPosition()).Length());
    if (!g_coming.there)
        ui::TheChat().AddSystem(Format(KindOf(model) == KIND_BOAT
                                           ? TR("%s ждёт вас на воде. Метка на радаре.", "Your %s waits on the water. It is on the radar.")
                                           : TR("%s ждёт вас на ближайшей улице. Метка на радаре.", "Your %s waits on the nearest street. It is on the radar."),
                                       NameOf(model).c_str()));
    g_coming = {};
}

// An aircraft called to an airport: onto the first free spot of its runway once our player is there. The car that is out
// may be what brought the player: it goes back when they have left it
void StepWaiting(CPlayerPed* me) {
    if (g_wait.slot < 0 || g_coming.slot >= 0 || g_coming.model >= 0 || NowMs() - g_wait.lookMs < 500) return;
    g_wait.lookMs = NowMs();
    const Slot& s = g_slots[g_wait.slot];
    const Spot *first = g_wait.Spots(), *last = first + g_wait.Count();
    CVector from = me->GetPosition();
    auto away = [&](const Spot& p) { return std::hypot(p.x - from.x, p.y - from.y); };
    if (std::none_of(first, last, [&](const Spot& p) { return away(p) < 200.0f; })) return;
    if (me->AreaCode() != 0 || Hindered(me) || DangerousNow()) return;
    if (CVehicle* v = OutCar(); v && Occupied(v)) {
        if (!std::exchange(g_wait.told, true))
            ui::TheChat().AddSystem(Format(g_wait.pad ? TR("Выйдите из %s: %s появится на площадке.", "Get out of your %s: the %s will be on the helipad.")
                                                      : TR("Выйдите из %s: %s появится на полосе.", "Get out of your %s: the %s will be on the runway."),
                                           NameOf(v->ModelIndex()).c_str(), NameOf(s.Model()).c_str()));
        return;
    }
    if (!IsModelLoaded(s.Model())) return RequestModel(s.Model());
    float radius = RadiusOf(s.Model());
    for (const Spot* it = first; it != last; ++it) {
        const Spot& p = *it;
        CVector at{p.x, p.y, p.z};
        float z = 0.0f;
        if (away(p) > 200.0f || !GroundAt(at, z) || std::fabs(z - p.z) > 2.0f) continue;
        at.z = z;
        if (!Free(at, radius)) {
            // our own player standing on it
            if (g_wait.pad && FreeOfCars(at, radius) && std::hypot(at.x - from.x, at.y - from.y) < radius + 2.0f && !std::exchange(g_wait.told, true))
                ui::TheChat().AddSystem(Format(TR("Отойдите с площадки: %s сядет на неё.", "Step off the helipad: your %s lands on it."), NameOf(s.Model()).c_str()));
            continue;
        }
        g_coming = {};
        g_coming.slot = g_wait.slot;
        g_coming.there = true;
        g_coming.pos = at;
        g_coming.heading = p.heading / 57.29578f;
        g_coming.until = NowMs() + 12000;
        return;
    }
}

// ---------------------------------------------------------------- the one that is out
void Wrecked(CVehicle* v) {
    Slot& s = g_slots[g_out];
    s.destroyed = true;
    SetCreatedBy(v, kByRandom);  // the wreck goes as any other
    LOGI("Personal vehicle %d (model %d) is destroyed", g_out + 1, (int)s.Model());
    ui::TheChat().AddError(Format(TR("%s: уничтожен. Вернуть его можно в окне транспорта за $%d.",
                                     "Your %s is destroyed. Get it back in the vehicles window for $%d."),
                                  NameOf(s.Model()).c_str(), kRecoverPrice));
    g_out = g_handle = -1;
    Save();
}

void SayBack(int model) {
    ui::TheChat().AddSystem(Format(IsAircraft(KindOf(model)) ? TR("%s снова в вашем ангаре.", "Your %s is back in your hangar.")
                                                             : TR("%s снова в вашем гараже.", "Your %s is back in your garage."),
                                   NameOf(model).c_str()));
}

// what the player drove last may become a personal one: not a mission's car, nor another player's
bool Offerable(CVehicle* v) {
    NetVehicle* nv = v ? Vehicles::Instance().Find(v) : nullptr;
    return v && v->CreatedBy() != kByMission && !v->IsTrain() && !(nv && g_orphans.count(nv->netId)) &&
           !(nv && (Vehicles::Instance().IsMirror(*nv) || nv->script || nv->personalOf != 0xFF)) && !Occupied(v) && v->Health() >= 250.0f;
}

// whoever sits in it out where they sit (the other players' copies here too: their games put them right): the game deletes
// a car's people with it
void Empty(CVehicle* v) {
    auto out = [](CPed* p) {
        if (p && IsPedValid(p)) Cmd(0x0362).I(GetPedRef(p)).F(p->GetPosition().x).F(p->GetPosition().y).F(p->GetPosition().z).Run();
    };  // WARP_CHAR_FROM_CAR_TO_COORD
    out(v->Driver());
    for (int i = 0; i < 8; ++i) out(v->Passengers()[i]);
}

// our player alone in it, at the wheel
bool OnlyMe(CVehicle* v, CPlayerPed* me) {
    if (v->Driver() != me) return false;
    for (int i = 0; i < 8; ++i)
        if (v->Passengers()[i]) return false;
    return true;
}

// Out of a vehicle that is about to go, onto the ground it stands on: beside it on the same surface (a helipad on a roof
// too), else where it stands. Never in the air where its seat was
void ToGround(CPlayerPed* me, CVehicle* v) {
    CVector c = v->GetPosition(), at = c;
    float under = 0.0f, z = 0.0f, h = v->GetHeading(), r = RadiusOf(v->ModelIndex());
    bool found = GroundAt(c, under);
    if (found) at.z = under;
    for (float d : {r * 0.5f + 2.0f, r + 2.0f})
        for (float turn : {0.0f, 3.1416f, 1.5708f, -1.5708f}) {  // beside it, then ahead and behind
            CVector p = c + CVector{std::cos(h + turn) * d, std::sin(h + turn) * d, 0.0f};
            if (!found || !GroundAt(p, z) || std::fabs(z - under) > 1.0f || WaterAt(p.x, p.y) > z) continue;
            at = {p.x, p.y, z};
            goto out;
        }
out:
    Cmd(0x0362).I(GetPedRef(me)).F(at.x).F(at.y).F(at.z + 1.0f).Run();  // WARP_CHAR_FROM_CAR_TO_COORD: on its feet
}

// standing on its wheels or skids, still
bool Landed(CVehicle* v) {
    void* mi = ModelInfoOf(v->ModelIndex());
    void* col = mi ? Field<void*>(mi, 0x14) : nullptr;  // CBaseModelInfo::m_pColModel
    float z = 0.0f;
    CVector c = v->GetPosition();
    return col && v->MoveSpeed().Length() < 0.01f && GroundAt(c, z) && c.z + Field<float>(col, 0x08) - z < 1.0f;
}

// An aircraft where it is kept without a door. Landed there with our player at the wheel: the question (another one is
// offered, ours opens the window to put it away). Left standing there, its player walked off: ours goes back to its place,
// another one is offered (it stands there meanwhile)
void StepPads(CPlayerPed* me) {
    if (NowMs() - g_padMs < 500) return;
    g_padMs = NowMs();
    if (CVehicle* in = me->InVehicle() ? me->Vehicle() : nullptr; in && in->Driver() == me && IsAircraft(KindOf(in->ModelIndex()))) {
        int handle = GetVehicleRef(in);
        bool ours = in == OutCar();
        // ours stopped inside a hangar with a door opens the window too: its door keeps it, the window paints it
        bool here = KeptAt(in) || (ours && InHangar(in->GetPosition()));
        if (!Landed(in) || !here || me->AreaCode() != 0 || Hindered(me) || (!ours && (!Offerable(in) && !OnlyMe(in, me)))) {
            g_landedAsk = -1, g_padSince = 0;
            return;
        }
        if (g_landedAsk == handle || g_offered >= 0) return;
        if (!g_padSince) g_padSince = NowMs();
        if (NowMs() - g_padSince < 1500) return;
        g_padSince = 0, g_landedAsk = handle;
        if (ours) {
            g_openWindow = true;
            return;
        }
        // a car is offered unoccupied; this one has its player in it, alone
        NetVehicle* nv = Vehicles::Instance().Find(in);
        if (in->CreatedBy() == kByMission || (nv && (Vehicles::Instance().IsMirror(*nv) || nv->script || nv->personalOf != 0xFF)) || in->Health() < 250.0f)
            return;
        LOGI("Aircraft (model %d) landed where aircraft are kept: offered", (int)in->ModelIndex());
        g_offered = handle, g_lastDriven = -1;
        g_offeredMs = NowMs();
        return;
    }
    g_landedAsk = -1;
    CVehicle* v = OutCar();
    bool ours = v && g_drove && !Occupied(v) && IsAircraft(KindOf(v->ModelIndex()));
    if (!ours) {
        v = g_offered < 0 ? GetVehicle(g_lastDriven) : nullptr;
        if (v && (!IsAircraft(KindOf(v->ModelIndex())) || !Offerable(v))) v = nullptr;
    }
    if (!v || me->InVehicle() || me->AreaCode() != 0 || Hindered(me) || v->MoveSpeed().Length() > 0.01f ||
        (v->GetPosition() - me->GetPosition()).Length() < 15.0f || !KeptAt(v)) {
        g_padSince = 0;
        return;
    }
    if (!g_padSince) g_padSince = NowMs();
    if (NowMs() - g_padSince < 1500) return;
    g_padSince = 0;
    if (ours) {
        SayBack(v->ModelIndex());
        return Away();
    }
    LOGI("Aircraft (model %d) left where aircraft are kept: offered", (int)v->ModelIndex());
    g_offered = std::exchange(g_lastDriven, -1);
    g_offeredMs = NowMs();
}

// The signs of the places that keep aircraft without a door: the game's marker of the missions (C3dMarkers::PlaceMarkerSet,
// each frame), a ring in light blue on the ground and an arrow over it; on a helipad the ring is where to land
void PlaceSigns(CPlayerPed* me) {
    if (me->AreaCode() != 0) return;
    CVector at = me->GetPosition();
    uint32_t id = 0x5A1C0000u;  // ours, far from the scripts' numbers
    auto sign = [&](float x, float y, float z, float radius) {
        id += 2;
        if (std::hypot(x - at.x, y - at.y) > 200.0f || Locked({x, y, z})) return;
        CVector ring{x, y, z}, arrow{x, y, z + radius + 3.0f};
        // the game draws its cylinder at 0.6 of the size it is given (measured from above)
        Call<0x725BA0>(id, (uint16_t)1, &ring, radius / 0.6f, (uint8_t)70, (uint8_t)170, (uint8_t)255, (uint8_t)70, (uint16_t)2048, 0.1f, (int16_t)0);
        Call<0x725BA0>(id + 1, (uint16_t)0, &arrow, 2.0f, (uint8_t)70, (uint8_t)170, (uint8_t)255, (uint8_t)200, (uint16_t)1024, 0.2f, (int16_t)2);
    };
    for (const Zone& z : kZones) sign(z.x, z.y, z.z, 10.0f);
    for (const Pad& p : kPads)
        sign(p.spot.x, p.spot.y, p.spot.z, kPadRadius);
    // the hangars with a door: the middle of their floor, where ours stops for the window. Their box's z lies under the floor
    // (measured: 0.84 m at Las Venturas, 0.33 m at Verdant Meadows), so on the ground under the roof, looked for from just above
    ForHangars([&](void* g, uint8_t) {
        CVector m = HangarMiddle(g);
        if (std::hypot(m.x - at.x, m.y - at.y) < 200.0f) {
            bool found = false;
            float z = Call<0x5696C0, float>(m.x, m.y, m.z + 3.0f, &found, (CEntity**)nullptr);  // CWorld::FindGroundZFor3DCoord
            if (found && z > m.z - 1.0f && z < m.z + 3.0f) m.z = z;
        }
        sign(m.x, m.y, m.z, 8.0f);
    });
    // the roofs' ways up and down: yellow, as the game's doors
    for (const RoofLink& l : kRoofs)
        for (const Spot* s : {&l.roof, &l.street}) {
            id += 2;
            if (std::hypot(s->x - at.x, s->y - at.y) > 100.0f || Locked({s->x, s->y, s->z})) continue;
            CVector ring{s->x, s->y, s->z}, arrow{s->x, s->y, s->z + 2.2f};
            Call<0x725BA0>(id, (uint16_t)1, &ring, kLinkRadius / 0.6f, (uint8_t)255, (uint8_t)200, (uint8_t)40, (uint8_t)110, (uint16_t)2048, 0.1f,
                           (int16_t)0);
            Call<0x725BA0>(id + 1, (uint16_t)0, &arrow, 0.8f, (uint8_t)255, (uint8_t)200, (uint8_t)40, (uint8_t)220, (uint16_t)1024, 0.2f, (int16_t)2);
        }
}

// Through a roof's marker: dark, then the other end once its ground is in memory, then light again
void StepRoofs(CPlayerPed* me) {
    CVector p = me->GetPosition();
    if (g_hop.stage == 1 && NowMs() >= g_hop.at) {
        Cmd(0x03CB).F(g_hop.to.x).F(g_hop.to.y).F(g_hop.to.z).Run();                          // LOAD_SCENE
        Cmd(0x00A1).I(GetPedRef(me)).F(g_hop.to.x).F(g_hop.to.y).F(g_hop.to.z + 1.0f).Run();  // SET_CHAR_COORDINATES
        Cmd(0x0173).I(GetPedRef(me)).F(g_hop.to.heading).Run();                               // SET_CHAR_HEADING
        g_hop.stage = 2, g_hop.at = NowMs() + 600;
        return;
    }
    if (g_hop.stage == 2 && NowMs() >= g_hop.at) {
        Cmd(0x016A).I(400).I(1).Run();  // DO_FADE in
        Cmd(0x01B4).I(0).I(1).Run();    // SET_PLAYER_CONTROL on
        g_hop.stage = 0;
        LOGI("Roof: our player came out at %.1f %.1f %.1f", g_hop.to.x, g_hop.to.y, g_hop.to.z);
        return;
    }
    if (g_hop.stage) return;
    float nearest = 1e9f;
    const Spot* to = nullptr;
    for (const RoofLink& l : kRoofs)
        for (int end = 0; end < 2; ++end) {
            const Spot& s = end ? l.street : l.roof;
            float d = std::hypot(s.x - p.x, s.y - p.y);
            if (std::fabs(s.z - (p.z - 1.0f)) > 2.0f || Locked({s.x, s.y, s.z})) continue;
            nearest = std::min(nearest, d);
            if (d < kLinkRadius) to = end ? &l.roof : &l.street;
        }
    if (!g_hopArmed) {
        g_hopArmed = nearest > kLinkRadius + 1.5f;
        return;
    }
    if (!to || me->InVehicle() || me->AreaCode() != 0 || Hindered(me)) return;
    g_hop.to = *to, g_hop.stage = 1, g_hop.at = NowMs() + 450;
    g_hopArmed = false;
    Cmd(0x016A).I(400).I(0).Run();  // DO_FADE out
    Cmd(0x01B4).I(0).I(0).Run();    // SET_PLAYER_CONTROL off
}

// The window's button: ours goes back to its place whoever sits in it, each where they sat. Run by another game (another
// player drives it), that game deletes it on our word
void Despawn() {
    CVehicle* v = OutCar();
    if (!v) return;
    NetVehicle* nv = Vehicles::Instance().Find(v);
    if (nv && Net().Online()) {
        Vehicles::Instance().ExpectGone(nv->netId);
        Writer w(proto::G_CAR_DESPAWN);
        w.U16(nv->netId);
        Net().Send(proto::CH_RELIABLE, w);
    }
    Capture(v, g_slots[g_out]);
    LOGI("Personal vehicle %d (model %d) put away from the window%s", g_out + 1, (int)v->ModelIndex(), Occupied(v) ? ", people in it" : "");
    if (nv && Vehicles::Instance().IsMirror(*nv)) {
        if (CPlayerPed* me = FindPlayerPed(0); me->InVehicle() && me->Vehicle() == v) {
            CVector p = me->GetPosition();
            Cmd(0x0362).I(GetPedRef(me)).F(p.x).F(p.y).F(p.z).Run();  // WARP_CHAR_FROM_CAR_TO_COORD: where we sat
        }
    } else {
        Empty(v);
        Delete(g_handle);
    }
    g_out = g_handle = -1;
    Save();
}

// ---------------------------------------------------------------- the personal vehicles of who left
void Announce(uint16_t netId, const Orphan& o) {
    Writer w(proto::G_ORPHAN_CAR);
    w.U16(netId);
    w.Str(o.owner, 24);
    w.Str(o.plate, 8);
    w.U8(o.kind);
    Net().Send(proto::CH_RELIABLE, w);
}

void HandleOrphan(uint8_t from, Reader& r) {
    uint16_t netId = r.U16();
    Orphan o;
    o.owner = r.Str(24);
    o.plate = CleanPlate(r.Str(8));
    o.kind = (Kind)std::min<uint8_t>(r.U8(), KIND_COUNT - 1);
    if (!r.Ok() || from == Net().MyId() || !netId || g_orphans.count(netId)) return;
    o.ms = NowMs();
    g_orphans[netId] = o;
    LOGI("Vehicle %04X: the personal one of %s, who left: open to all", netId, o.owner.c_str());
}

void HandleDespawn(uint8_t from, Reader& r) {
    uint16_t netId = r.U16();
    if (!r.Ok() || from == Net().MyId()) return;
    Vehicles::Instance().ExpectGone(netId);  // its removal comes from the game that runs it
    NetVehicle* nv = Vehicles::Instance().Find(netId);
    if (!nv || !Vehicles::Alive(*nv)) return;
    CPlayerPed* me = core::IsPlayerReady() ? FindPlayerPed(0) : nullptr;
    if (me && me->InVehicle() && me->Vehicle() == nv->veh) {
        CVector p = me->GetPosition();
        Cmd(0x0362).I(GetPedRef(me)).F(p.x).F(p.y).F(p.z).Run();  // WARP_CHAR_FROM_CAR_TO_COORD: where we sat
        LOGI("Vehicle %04X: its player put it away with us inside: out where we sat", netId);
    }
    if (nv->owner == Net().MyId()) {
        Empty(nv->veh);
        Delete(nv->handle);
    }
}

// its player left: the copy this game runs stays (Vehicles::KeptOnLeave), announced once networked under our own id
void Orphaned(uint8_t id) {
    auto it = g_theirs.find(id);
    if (it != g_theirs.end() && it->second.plateOn >= 0) {
        Candidate c;
        c.handle = it->second.plateOn;
        c.what.owner = it->second.owner.empty() ? Net().PeerName(id) : it->second.owner;
        c.what.plate = it->second.plate;
        c.what.kind = it->second.kind;
        c.ms = NowMs();
        g_candidates.push_back(c);
    }
    // the orphans that player's game ran go to the game that keeps them now, under new ids
    for (auto o = g_orphans.begin(); o != g_orphans.end();) {
        NetVehicle* nv = Vehicles::Instance().Find(o->first);
        if (nv && nv->owner == id) {
            g_candidates.push_back({nv->handle, o->second, NowMs()});
            o = g_orphans.erase(o);
        } else {
            ++o;
        }
    }
}

bool Back(const std::string& owner) {
    for (auto& [pid, peer] : Net().Peers())
        if (!_stricmp(peer.name.c_str(), owner.c_str())) return true;
    return false;
}

void StepOrphans(CPlayerPed* me) {
    if (!Net().Online() || NowMs() - g_orphanMs < 500) return;
    g_orphanMs = NowMs();
    for (auto c = g_candidates.begin(); c != g_candidates.end();) {
        CVehicle* v = GetVehicle(c->handle);
        NetVehicle* nv = v ? Vehicles::Instance().Find(v) : nullptr;
        bool old = NowMs() - c->ms > 10000;
        if (NowMs() - c->ms < 1500 || (v && !nv && !old)) {
            ++c;
            continue;
        }
        if (nv && nv->owner == Net().MyId() && Vehicles::Alive(*nv)) {
            c->what.plateOn = nv->handle;
            c->what.ms = NowMs();
            c->what.ours = true;
            g_orphans[nv->netId] = c->what;
            Announce(nv->netId, c->what);
            LOGI("Vehicle %04X: the personal one of %s, who left, stays here open to all", nv->netId, c->what.owner.c_str());
        }
        c = g_candidates.erase(c);
    }
    for (auto o = g_orphans.begin(); o != g_orphans.end();) {
        Orphan& w = o->second;
        NetVehicle* nv = Vehicles::Instance().Find(o->first);
        if (nv && !Vehicles::Alive(*nv)) nv = nullptr;
        // The vehicle sync forgets its cars while no one else is here, and networks them anew under other numbers once
        // someone comes (its player came back, 09.12: it stayed for good as an ordinary car). The game that runs it knows
        // it by its handle meanwhile, and says its new number.
        CVehicle* v = nv ? nv->veh : w.ours ? GetVehicle(w.plateOn) : nullptr;
        if (w.ours && v && !nv)
            if (NetVehicle* now = Vehicles::Instance().Find(v); now && now->netId != o->first && !g_orphans.count(now->netId)) {
                LOGI("Vehicle %04X: the personal one of %s, who left, is %04X now", o->first, w.owner.c_str(), now->netId);
                Orphan moved = w;
                g_orphans.erase(o);
                Announce(now->netId, g_orphans[now->netId] = moved);
                break;  // the map changed: the rest on the next look
            }
        if (!v) {
            if (!nv && NowMs() - w.ms < 10000 && !w.ours) ++o;
            else o = g_orphans.erase(o);
            continue;
        }
        int handle = GetVehicleRef(v);
        if (!w.ours && w.plateOn != handle) w.plateOn = handle, SetPlate(v, w.plate);
        if (SpawnerAllowed() || !Back(w.owner)) {
            ++o;
            continue;
        }
        if (!w.backMs) {
            w.backMs = NowMs();
            LOGI("Vehicle %04X: %s is back, its vehicle is locked and goes in 30 s", o->first, w.owner.c_str());
        }
        bool runs = nv ? nv->owner == Net().MyId() : w.ours;
        if (runs) Cmd(0x020A).I(handle).I(2).Run();  // LOCK_CAR_DOORS: locked
        if (me->InVehicle() && me->Vehicle() == v) {
            ToGround(me, v);
            ui::TheChat().AddSystem(Format(TR("%s вернулся и забирает свой транспорт.", "%s is back and takes their vehicle."), w.owner.c_str()));
        }
        if (runs && NowMs() - w.backMs > kOrphanGoesMs) {
            if (nv) {  // gone in every game: not kept for a player beside it (Vehicles::KeepsWhenDeleted)
                Vehicles::Instance().ExpectGone(nv->netId);
                Writer msg(proto::G_CAR_DESPAWN);
                msg.U16(nv->netId);
                Net().Send(proto::CH_RELIABLE, msg);
            }
            LOGI("Vehicle %04X: the personal one of %s goes", o->first, w.owner.c_str());
            Empty(v);
            Delete(handle);
            o = g_orphans.erase(o);
            continue;
        }
        ++o;
    }
}

// the workshop's orders on the one that is out
void StepWorkshop() {
    CVehicle* v = OutCar();
    if (!v) {
        g_paint[0] = g_paint[1] = -1, g_repair = false;
        return;
    }
    if (g_paint[0] >= 0 || g_paint[1] >= 0) {
        uint8_t* c = v->Colors();
        Cmd(0x0229).I(g_handle).I(g_paint[0] >= 0 ? g_paint[0] : c[0]).I(g_paint[1] >= 0 ? g_paint[1] : c[1]).Run();  // CHANGE_CAR_COLOUR
        g_paint[0] = g_paint[1] = -1;
    }
    if (std::exchange(g_repair, false)) {
        Cmd(0x0A30).I(g_handle).Run();  // FIX_CAR
        v->Health() = 1000.0f;
    }
    Capture(v, g_slots[g_out]);
}

void WatchOut() {
    if (g_out < 0 || NowMs() - g_lookMs < 1000) return;
    g_lookMs = NowMs();
    CVehicle* v = OutCar();
    if (!v) {  // a script or the game's own clearing took it away: nothing is lost
        LOGI("Personal vehicle %d is gone from the world: back in its place", g_out + 1);
        SayBack(g_slots[g_out].Model());
        g_out = g_handle = -1;
        return Save();
    }
    if (Cmd(0x0119).I(g_handle).Run() || v->Health() <= 0.0f) return Wrecked(v);  // IS_CAR_DEAD
    CVector p = v->GetPosition();
    bool under = v->AreaCode() == 0 && KindOf(v->ModelIndex()) != KIND_BOAT && p.z < WaterAt(p.x, p.y) - 1.5f;
    g_underWater = under ? g_underWater + 1 : 0;
    if (g_underWater >= 4) return Wrecked(v);
    if (p.z < -60.0f && !Occupied(v)) return Away();  // through the map, where its ground was not loaded
    Capture(v, g_slots[g_out]);
}

// ---------------------------------------------------------------- what the others know of it
void Tell() {
    if (!Net().Online()) return;
    CVehicle* v = OutCar();
    NetVehicle* nv = v ? Vehicles::Instance().Find(v) : nullptr;
    CPlayerPed* me = FindPlayerPed(0);
    Sent now;
    now.on = v != nullptr;
    now.netId = nv ? nv->netId : 0;
    if (v) now.plate = g_slots[g_out].plate, now.pos = v->GetPosition();
    now.driven = v && me->InVehicle() && me->Vehicle() == v;
    bool changed = now.on != g_sent.on ||
                   (now.on && (now.netId != g_sent.netId || now.plate != g_sent.plate || now.driven != g_sent.driven));
    uint64_t since = NowMs() - g_sent.ms;
    if (!changed && !(now.on && ((since > 1000 && (now.pos - g_sent.pos).Length() > 3.0f) || since > 15000))) return;
    now.ms = NowMs();
    g_sent = now;
    Writer w(proto::G_PERSONAL_CAR);
    w.Bool(now.on);
    w.U16(now.netId);
    w.U8(v ? KindOf(v->ModelIndex()) : KIND_CAR);
    w.Str(now.plate, 8);
    w.F32(now.pos.x);
    w.F32(now.pos.y);
    w.F32(now.pos.z);
    w.Bool(now.driven);
    Net().Send(proto::CH_RELIABLE, w);
}

// that player's car is an ordinary one here from now on
void Unmark(uint8_t id) {
    auto it = g_theirs.find(id);
    if (it == g_theirs.end()) return;
    if (NetVehicle* nv = Vehicles::Instance().Find(it->second.netId); nv && nv->personalOf == id) nv->personalOf = 0xFF;
    g_theirs.erase(it);
}

void Handle(uint8_t from, Reader& r) {
    bool on = r.Bool();
    Theirs t;
    t.netId = r.U16();
    t.kind = (Kind)std::min<uint8_t>(r.U8(), KIND_COUNT - 1);
    t.plate = CleanPlate(r.Str(8));
    t.pos.x = r.F32();
    t.pos.y = r.F32();
    t.pos.z = r.F32();
    t.driven = r.Bool();
    t.owner = Net().PeerName(from);
    if (!r.Ok() || from == Net().MyId()) return;
    if (!on) return Unmark(from);
    if (!std::isfinite(t.pos.x) || !std::isfinite(t.pos.y) || !std::isfinite(t.pos.z)) return;
    if ((t.netId >> 12) != from + 1) t.netId = 0;  // a car is announced under its own game's numbers (EnsureNetworked)
    auto it = g_theirs.find(from);
    if (it != g_theirs.end() && it->second.netId == t.netId && it->second.plate == t.plate) t.plateOn = it->second.plateOn;
    else Unmark(from);
    g_theirs[from] = t;
}

void MarkTheirs() {
    for (auto& [id, t] : g_theirs) {
        NetVehicle* nv = t.netId ? Vehicles::Instance().Find(t.netId) : nullptr;
        if (!nv || !Vehicles::Alive(*nv)) continue;
        nv->personalOf = id;
        t.pos = nv->veh->GetPosition();
        if (t.plateOn == nv->handle) continue;
        t.plateOn = nv->handle;
        SetPlate(nv->veh, t.plate);
        LOGI("Vehicle %04X is the personal one of player %d, plate \"%s\"", nv->netId, id, t.plate.c_str());
    }
}

// Its player left or began its world anew, and takes the car along. The copies of that player's own go with the vehicle
// sync (Vehicles::KeptOnLeave); one this game ran at that moment (our player drove it last) goes here
void TakenAlong(uint8_t id) {
    auto it = g_theirs.find(id);
    if (it == g_theirs.end()) return;
    NetVehicle* nv = core::IsPlayerReady() ? Vehicles::Instance().Find(it->second.netId) : nullptr;
    if (nv && Vehicles::Alive(*nv) && !Vehicles::Instance().IsMirror(*nv)) {
        if (Occupied(nv->veh)) SetCreatedBy(nv->veh, kByRandom);
        else Delete(nv->handle);
    }
    Unmark(id);
}

// ---------------------------------------------------------------- the question at a garage
void StepOffer() {
    if (g_offered < 0) return;
    CVehicle* v = GetVehicle(g_offered);
    if (!v) {
        g_offered = g_accept = -1;
        return;
    }
    if (g_accept < 0) {
        if (NowMs() - g_offeredMs > 120000) Decline();  // no answer
        return;
    }
    int slot = std::exchange(g_accept, -1), handle = std::exchange(g_offered, -1), model = v->ModelIndex();
    CPlayerPed* me = FindPlayerPed(0);
    if (Occupied(v) && !OnlyMe(v, me)) return;
    if (Occupied(v)) ToGround(me, v);  // asked as it landed, our player still in it
    if (slot == g_wait.slot) g_wait = {};
    if (slot == g_out) {  // replaced while it is out: it stays there as an ordinary car
        if (CVehicle* old = OutCar()) SetCreatedBy(old, kByRandom);
        g_out = g_handle = -1;
    }
    Slot s;
    s.used = true;
    s.plate = g_acceptPlate;
    Capture(v, s);
    g_slots[slot] = s;
    Delete(handle);
    Save();
    LOGI("Personal vehicle %d: model %d, plate \"%s\"", slot + 1, model, s.plate.c_str());
    ui::TheChat().AddSystem(Format(TR("%s: теперь это ваш личный транспорт.", "The %s is your personal vehicle now."), NameOf(model).c_str()));
}

class PersonalCars : public Module {
public:
    const char* Name() const override { return "PersonalCars"; }
    void OnInstallHooks() override {
        Net().SetHandler(proto::G_PERSONAL_CAR, &Handle);
        Net().SetHandler(proto::G_CAR_DESPAWN, &HandleDespawn);
        Net().SetHandler(proto::G_ORPHAN_CAR, &HandleOrphan);
    }
    void OnSessionStart() override {
        g_sent = {};
        g_theirs.clear();
        g_orphans.clear(), g_candidates.clear();
    }
    void OnSessionEnd() override {
        g_theirs.clear();
        g_orphans.clear(), g_candidates.clear();  // ordinary cars from now on
    }
    void OnPeerJoin(uint8_t) override {
        g_sent = {};
        for (auto& [netId, o] : g_orphans)  // the newcomer learns of those this game runs
            if (NetVehicle* nv = Vehicles::Instance().Find(netId); nv && nv->owner == Net().MyId()) Announce(netId, o);
    }
    void OnPeerResync(uint8_t id) override {
        g_sent = {};
        TakenAlong(id);
    }
    void OnPeerLeave(uint8_t id) override {
        Orphaned(id);
        Unmark(id);
    }
    void OnGameShutdown() override {
        // a partner's game loads the host's world again as the story goes on, or after a lost connection: its car comes
        // back where it stood (ComeBack)
        g_back = {};
        if (g_out >= 0 && m_place.there) {
            g_back = m_place;
            g_back.slot = g_out;
            g_back.until = NowMs() + 180000;
        }
        Forget();
    }
    void OnGameStarted() override {
        Forget();
        if (!Net().Online() || Net().IsHost()) g_wait = {};  // a partner's world loaded anew: it still waits there
        m_startedMs = NowMs();
    }
    void OnPreProcess() override {
        if (core::IsPlayerReady()) PlaceSigns(FindPlayerPed(0));
    }
    void OnGameExit() override {
        if (g_dirty) Save();
    }
    void OnPostProcess() override {
        if (!core::IsPlayerReady()) return;
        Load();
        CPlayerPed* me = FindPlayerPed(0);
        if (me->InVehicle() && me->Vehicle() && me->Vehicle()->Driver() == me) {
            g_lastDriven = GetVehicleRef(me->Vehicle());
            if (me->Vehicle() == OutCar()) g_drove = true;
        }
        ComeBack(me);
        if (std::exchange(g_wantAway, false)) Despawn();
        StepOffer();
        StepPads(me);
        StepRoofs(me);
        StepOrphans(me);
        StepWorkshop();
        StepWaiting(me);
        StepComing();
        WatchOut();
        m_place = {};
        if (CVehicle* v = OutCar()) {
            m_place.there = true;
            m_place.pos = v->GetPosition();
            m_place.heading = v->GetHeading();
            m_place.drive = v->Driver() == me;
        }
        Tell();
        if (NowMs() - m_markMs > 500) m_markMs = NowMs(), MarkTheirs();
        if (g_dirty && NowMs() - g_savedMs > 10000) Save();
    }

private:
    void Forget() {
        if (g_dirty) Save();
        g_out = g_handle = g_offered = g_accept = g_lastDriven = -1;
        g_spawnLedger = {};
        g_coming = {};
        g_wantAway = false;
        g_paint[0] = g_paint[1] = -1, g_repair = false;
        g_padSince = 0, g_landedAsk = -1, g_openWindow = false;
        if (g_hop.stage) Cmd(0x016A).I(0).I(1).Run(), Cmd(0x01B4).I(0).I(1).Run();  // DO_FADE in, control back
        g_hop = {}, g_hopArmed = true;
        m_place = {};
        for (auto& [id, t] : g_theirs) t.plateOn = -1;
    }
    void ComeBack(CPlayerPed* me) {
        if (g_back.slot < 0) return;
        if (NowMs() > g_back.until || (Net().Online() && Net().IsHost()) || g_out >= 0 || g_coming.slot >= 0) {
            g_back = {};
            return;
        }
        // once our player stands where the world left it, on its own ground
        if (NowMs() - m_startedMs < 3000 || !Net().Online() || me->AreaCode() != 0 || cam::WideScreenOn() || GetPad(0)->DisablePlayerControls)
            return;
        float z = 0.0f, d = (g_back.pos - me->GetPosition()).Length();
        Kind kind = KindOf(g_slots[g_back.slot].Model());
        // an aircraft that was flying stays in its hangar: it starts from a runway only
        if (d < 150.0f && kind != KIND_BOAT && GroundAt(g_back.pos, z) && (!IsAircraft(kind) || g_back.pos.z - z < 6.0f)) {
            g_coming = g_back;
            g_coming.pos.z = z;
            g_coming.drive = g_back.drive && d < 30.0f;
            g_coming.until = NowMs() + 15000;
        }
        g_back = {};
    }
    Coming m_place;  // of the one that is out (there: it is)
    uint64_t m_startedMs = 0, m_markMs = 0;
};

PersonalCars g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;

// ---------------------------------------------------------------- the marks
// clang-format off
constexpr uint16_t kIcons[KIND_COUNT][16] = {
    {0x0000, 0x0000, 0x0FF0, 0x1818, 0x300C, 0x300C, 0x7FFE, 0xFFFF, 0xCFF3, 0xCFF3, 0xFFFF, 0xFFFF, 0x7FFE, 0x381C, 0x381C, 0x0000},  // a car from the front
    {0x0000, 0x0060, 0x0030, 0x1830, 0x3E70, 0x1FF0, 0x0FF0, 0x7BDE, 0xCDB3, 0x87A1, 0xB7AD, 0x84A1, 0xCC33, 0x781E, 0x0000, 0x0000},  // a motorbike
    {0x0100, 0x0180, 0x01C0, 0x01E0, 0x01F0, 0x01F8, 0x01FC, 0x0100, 0xFFFF, 0x7FFE, 0x7FFE, 0x3FFC, 0x1FF8, 0x0000, 0xCCCC, 0x3333},  // a boat
    {0x0180, 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0x07E0, 0x1FF8, 0x7FFE, 0xFFFF, 0xC3C3, 0x03C0, 0x03C0, 0x07E0, 0x0FF0, 0x0DB0, 0x0000},  // a plane from above
    {0x0000, 0x7FFE, 0x0180, 0x0180, 0x0FF0, 0x19F9, 0x31FF, 0x31FF, 0x3FF1, 0x3FE0, 0x1FE0, 0x0480, 0x3FF8, 0x0000, 0x0000, 0x0000},  // a helicopter
};
// clang-format on
// a helipad's H: the way up to a roof that has one (kRoofs), in the yellow of its marker
constexpr uint16_t kRoofIcon[16] = {0x0000, 0x0000, 0x1C38, 0x1C38, 0x1C38, 0x1C38, 0x1C38, 0x1FF8,
                                    0x1FF8, 0x1C38, 0x1C38, 0x1C38, 0x1C38, 0x1C38, 0x0000, 0x0000};
constexpr int kRoofMark = KIND_COUNT;  // its place among the kinds in MarkOf's pictures
const CRGBA kOrphanColour{150, 150, 150, 255};  // the vehicle of a player who left: nobody's colour
const CRGBA kRoofColour{255, 220, 0, 255};
const CRGBA kPadColour{70, 170, 255, 255};  // the helipads on the ground: the light blue of their sign

constexpr int kMarkSprite = 41;               // RADAR_SPRITE_WAYPOINT: its slot holds our picture while it is drawn
constexpr uintptr_t kBlipSprites = 0xBAA250;  // CRadar::RadarBlipSprites: CSprite2d, its RwTexture* alone
std::map<uint32_t, void*> g_marks;            // RwTexture* by kind and colour

void* MarkOf(int kind, const CRGBA& c) {
    const uint16_t* rows = kind < KIND_COUNT ? kIcons[kind] : kRoofIcon;
    uint32_t key = (uint32_t)kind << 24 | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
    if (auto it = g_marks.find(key); it != g_marks.end()) return it->second;
    if (g_marks.size() >= 24) {  // the colours were changed over and over
        for (auto& [k, t] : g_marks)
            if (t) Call<0x7F3820>(t);  // RwTextureDestroy (its raster with it)
        g_marks.clear();
    }
    void*& made = g_marks[key];  // stays null for one that failed
    constexpr int kSize = 64, kEdge = 4, kZoom = (kSize - 2 * kEdge) / 16;  // the 16 pixels enlarged, a black edge around
    constexpr int kPad = (kSize - 16 * kZoom) / 2;
    void* raster = Call<0x7FB230, void*>(kSize, kSize, 32, 0x0504);  // RwRasterCreate: rwRASTERTYPETEXTURE | rwRASTERFORMAT8888
    auto* out = raster ? Call<0x7FB2D0, uint8_t*>(raster, (uint8_t)0, 1) : nullptr;  // RwRasterLock(rwRASTERLOCKWRITE)
    if (!out) {
        if (raster) Call<0x7FB020>(raster);  // RwRasterDestroy
        LOGW("Personal vehicles: no picture for the map's mark");
        return nullptr;
    }
    auto solid = [&](int x, int y) {
        x -= kPad, y -= kPad;
        return x >= 0 && y >= 0 && x < 16 * kZoom && y < 16 * kZoom && ((rows[y / kZoom] >> (15 - x / kZoom)) & 1);
    };
    int stride = Field<int32_t>(raster, 0x18);
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x) {
            bool in = solid(x, y), edge = false;
            for (int dy = -kEdge; !in && dy <= kEdge; ++dy)
                for (int dx = -kEdge; dx <= kEdge; ++dx) edge = edge || solid(x + dx, y + dy);
            uint8_t* q = out + y * stride + x * 4;  // B G R A
            q[0] = in ? c.b : 0, q[1] = in ? c.g : 0, q[2] = in ? c.r : 0, q[3] = in ? 255 : edge ? 230 : 0;
        }
    Call<0x7FAEC0>(raster);                          // RwRasterUnlock
    made = Call<0x7F37C0, void*>(raster);            // RwTextureCreate
    if (made) Field<uint32_t>(made, 0x50) = 0x3302;  // RwTexture::filterAddressing: linear, clamped (no mipmaps)
    return made;
}

// The game's plane (RADAR_SPRITE_AIRYARD) in a player's colour: a copy of its texture, its lightness turned into that
// colour, its black edge kept (as features/waypoint does with its own). Null when it could not be made: our picture then
constexpr int kPlaneSprite = 5;
std::map<uint32_t, void*> g_planes;  // RwTexture* by colour
void* PlaneOf(const CRGBA& c) {
    uint32_t key = (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
    if (auto it = g_planes.find(key); it != g_planes.end()) return it->second;
    if (g_planes.size() >= 24) {
        for (auto& [k, t] : g_planes)
            if (t) Call<0x7F3820>(t);  // RwTextureDestroy
        g_planes.clear();
    }
    void*& made = g_planes[key];
    auto* tex = Ref<uint8_t*>(kBlipSprites + kPlaneSprite * 4);
    auto* src = tex ? Field<uint8_t*>(tex, 0x00) : nullptr;  // RwTexture::raster
    // a sprite kept compressed (DXT) is no row of pixels (RwD3D9RasterIsCompressed)
    if (!src || Field<int32_t>(src, 0x14) != 32 || Call<0x820C90, int>(src)) return nullptr;
    int w = Field<int32_t>(src, 0x0C), h = Field<int32_t>(src, 0x10);
    void* dst = Call<0x7FB230, void*>(w, h, 32, 0x0504);  // RwRasterCreate: rwRASTERTYPETEXTURE | rwRASTERFORMAT8888
    auto* in = dst ? Call<0x7FB2D0, uint8_t*>(src, (uint8_t)0, 2) : nullptr;  // RwRasterLock(rwRASTERLOCKREAD)
    int inStride = Field<int32_t>(src, 0x18);
    auto* out = in ? Call<0x7FB2D0, uint8_t*>(dst, (uint8_t)0, 1) : nullptr;  // rwRASTERLOCKWRITE
    if (out) {
        int outStride = Field<int32_t>(dst, 0x18);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const uint8_t* p = in + y * inStride + x * 4;  // B G R A
                uint8_t* q = out + y * outStride + x * 4;
                int light = std::max({p[0], p[1], p[2]});
                q[0] = (uint8_t)(light * c.b / 255), q[1] = (uint8_t)(light * c.g / 255), q[2] = (uint8_t)(light * c.r / 255);
                q[3] = p[3];
            }
    }
    if (out) Call<0x7FAEC0>(dst);  // RwRasterUnlock
    if (in) Call<0x7FAEC0>(src);
    if (!out) {
        if (dst) Call<0x7FB020>(dst);  // RwRasterDestroy
        LOGW("Personal vehicles: no copy of the plane's sprite in a colour");
        return nullptr;
    }
    made = Call<0x7F37C0, void*>(dst);  // RwTextureCreate
    if (made) Field<uint32_t>(made, 0x50) = (Field<uint32_t>(tex, 0x50) & ~0xFFu) | 2u;  // the game's addressing, linear
    return made;
}

// a sprite's slot holding another picture for the game's own drawing (its size is the radar's, whatever mod sets it)
void DrawIn(int slot, void* texture, const CVector& pos, bool atEdge) {
    CVector2D world{pos.x, pos.y}, radar, screen;
    Call<0x583530>(&radar, &world);           // CRadar::TransformRealWorldPointToRadarSpace
    float d = Call<0x5832F0, float>(&radar);  // CRadar::LimitRadarPoint: onto the radar's edge
    if (d > 1.0f && !atEdge && !MenuActive()) return;
    Call<0x583480>(&screen, &radar);  // CRadar::TransformRadarPointToScreenSpace
    void*& sprite = Ref<void*>(kBlipSprites + slot * 4);
    void* own = sprite;
    if (texture) sprite = texture;
    Call<0x585FF0>((uint16_t)slot, screen.x, screen.y, (uint8_t)255);  // CRadar::DrawRadarSprite
    sprite = own;
}

// in the colour of its player's nickname: the marks' own default blue is dark and the same for all. A plane is the game's
// own plane, the one of the hangars
void DrawMarkIn(Kind kind, const CVector& pos, const CRGBA& c, bool atEdge) {
    if (kind == KIND_PLANE)
        if (void* plane = PlaneOf(c)) return DrawIn(kPlaneSprite, plane, pos, atEdge);
    if (void* mark = MarkOf(kind, c)) DrawIn(kMarkSprite, mark, pos, atEdge);
}
void DrawMark(Kind kind, const CVector& pos, uint8_t player, bool atEdge) {
    uint32_t argb = NameColour(player);
    DrawMarkIn(kind, pos, {(uint8_t)(argb >> 16), (uint8_t)(argb >> 8), (uint8_t)argb, 255}, atEdge);
}

// the ways up to the helipad roofs, at their street end: of the cities the story has opened
void DrawRoofs() {
    for (const RoofLink& l : kRoofs) {
        CVector p{l.street.x, l.street.y, l.street.z};
        if (!Locked(p))
            if (void* mark = MarkOf(kRoofMark, kRoofColour)) DrawIn(kMarkSprite, mark, p, false);
    }
}

// the places that keep aircraft, as the game marks an airport: of the cities the story has opened
void DrawHangars() {
    auto mark = [](const CVector& p) {
        if (!Locked(p)) DrawIn(kPlaneSprite, nullptr, p, false);
    };
    for (const Zone& z : kZones) mark({z.x, z.y, z.z});
    ForHangars([&](void* g, uint8_t type) {
        if (type == 44) mark(HangarMiddle(g));
    });
    mark({kVerdantHangar[0], kVerdantHangar[1], kVerdantHangar[2]});
}

// the helipads on the ground: an H in the light blue of their sign (those on roofs show the way up instead)
void DrawPads() {
    for (const Pad& p : kPads) {
        CVector at{p.spot.x, p.spot.y, p.spot.z};
        if (!p.roof && !Locked(at))
            if (void* mark = MarkOf(kRoofMark, kPadColour)) DrawIn(kMarkSprite, mark, at, false);
    }
}
}  // namespace

const uint16_t* IconRows(Kind kind) { return kIcons[kind < KIND_COUNT ? kind : KIND_CAR]; }

void DrawMarks() {
    if (!core::IsPlayerReady()) return;
    CPlayerPed* me = FindPlayerPed(0);
    DrawHangars();
    DrawPads();
    DrawRoofs();
    if (Cfg().partnerCars && Net().Online()) {
        for (auto& [id, t] : g_theirs)
            if (!t.driven) DrawMark(t.kind, t.pos, id, false);
        for (auto& [netId, o] : g_orphans)  // open to all: grey, where it stands
            if (NetVehicle* nv = Vehicles::Instance().Find(netId); nv && Vehicles::Alive(*nv) && !(me->InVehicle() && me->Vehicle() == nv->veh))
                DrawMarkIn(o.kind, nv->veh->GetPosition(), kOrphanColour, false);
    }
    if (CVehicle* v = OutCar(); v && !(me->InVehicle() && me->Vehicle() == v))
        DrawMark(KindOf(v->ModelIndex()), v->GetPosition(), Net().MyId(), true);
    if (g_wait.slot >= 0) {
        const Spot& s = g_wait.Spots()[0];
        DrawMark(KindOf(g_slots[g_wait.slot].Model()), {s.x, s.y, s.z}, Net().MyId(), true);
    }
}

std::string CleanPlate(const std::string& text) {
    std::string s;
    for (unsigned char c : text) {
        if (c >= 128) continue;
        c = (unsigned char)std::toupper(c);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') s += (char)c;
        else if (c == '_' || c == '-' || c == '.') s += ' ';
    }
    size_t first = s.find_first_not_of(' ');
    return first == std::string::npos ? std::string() : s.substr(first, 8);
}

Info Get(int slot) {
    Load();
    Info i;
    if (slot < 0 || slot >= kSlots || !g_slots[slot].used) return i;
    const Slot& s = g_slots[slot];
    i.state = s.destroyed ? State::Destroyed : slot == g_out ? State::Out : slot == g_coming.slot ? State::Coming : slot == g_wait.slot ? State::Waiting : State::Garage;
    if (slot == g_wait.slot) i.where = g_wait.Name();
    i.name = NameOf(s.Model());
    i.plate = s.plate;
    i.kind = KindOf(s.Model());
    i.condition = std::clamp((int)std::lround(s.health / 10.0f), 1, 100);
    return i;
}

int FreeSlot() {
    Load();
    bool air = OfferedAircraft();
    for (int i = air ? kCarSlots : 0; i < (air ? kSlots : kCarSlots); ++i)
        if (!g_slots[i].used) return i;
    return -1;
}

bool TakeOut(int slot, std::string& error, bool& quiet) {
    quiet = false;
    if (slot < 0 || slot >= kSlots || !g_slots[slot].used || g_slots[slot].destroyed || slot == g_out) return false;
    if (!IsVehicleModel(g_slots[slot].Model())) {
        error = TR("Этой модели нет в вашей игре.", "Your game has no such model.");
        return false;
    }
    if (!MayCall(error, quiet)) return false;
    if (int model = g_slots[slot].Model(); IsAircraft(KindOf(model))) {
        g_coming = {};
        g_wait = {};
        g_wait.slot = slot;
        CVector me = FindPlayerPed(0)->GetPosition();
        g_wait.pad = KindOf(model) == KIND_HELI;
        g_wait.place = g_wait.pad ? NearestPad(me) : NearestAirport(me);
        LOGI("Personal vehicle %d (model %d) waits: %s", slot + 1, model, g_wait.Log());
        ui::TheChat().AddSystem(Format(TR("%s ждёт вас: %s. Метка на карте.", "Your %s waits for you: %s. It is on the map."), NameOf(model).c_str(),
                                       g_wait.Name()));
        return true;
    }
    if (CVehicle* v = OutCar(); v && Occupied(v)) {
        error = TR("В вашем транспорте кто-то сидит.", "Someone is in your vehicle.");
        return false;
    }
    g_wait = {};
    g_coming = {};
    g_coming.slot = slot;
    g_coming.until = NowMs() + 12000;
    return true;
}

void StopWaiting() {
    if (g_coming.slot >= 0 && g_coming.slot == g_wait.slot) g_coming = {};
    g_wait = {};
}

bool OpenWindow() { return std::exchange(g_openWindow, false); }

bool PutAway(std::string&) {
    if (!OutCar()) return false;
    g_wantAway = true;  // whoever sits in it gets out where they sit
    return true;
}

bool Recover(int slot, std::string& error) {
    if (slot < 0 || slot >= kSlots || !g_slots[slot].used || !g_slots[slot].destroyed) return false;
    int32_t& money = PlayerInfos()[0].money;
    if (money < kRecoverPrice) {
        error = Format(TR("Не хватает денег: нужно $%d.", "Not enough money: it takes $%d."), kRecoverPrice);
        return false;
    }
    money -= kRecoverPrice;
    Slot& s = g_slots[slot];
    s.destroyed = false;
    s.health = 1000.0f;
    auto adjusted = std::move(s.look.adjusted);
    int8_t dirt = s.look.dirt;
    s.look = VehicleLook();  // whole again, its parts as they were fitted
    s.look.adjusted = std::move(adjusted);
    s.look.dirt = dirt;
    Save();
    LOGI("Personal vehicle %d bought back", slot + 1);
    return true;
}

bool Offered() { return g_offered >= 0 && g_accept < 0; }
std::string OfferedName() {
    CVehicle* v = GetVehicle(g_offered);
    return v ? NameOf(v->ModelIndex()) : std::string();
}
bool OfferedAircraft() {
    CVehicle* v = GetVehicle(g_offered);
    return v && IsAircraft(KindOf(v->ModelIndex()));
}
void Accept(int slot, const std::string& plate) {
    if (!Offered() || slot < 0 || slot >= kSlots || OfferedAircraft() != (slot >= kCarSlots)) return;
    g_accept = slot;
    g_acceptPlate = CleanPlate(plate);
}
void Decline() {
    int h = std::exchange(g_offered, -1);
    g_accept = -1;
    if (h >= 0 && GetVehicle(h) && g_declined) g_declined(h);
}
void SetDeclined(void (*store)(int handle)) { g_declined = store; }
bool IsOurs(CVehicle* v) { return v && v == OutCar(); }

CVehicle* DoorShut(bool (*inside)(void*, const CVector&), void* garage) {
    if (!core::IsPlayerReady()) return nullptr;
    if (CVehicle* v = OutCar(); v && !Occupied(v) && inside(garage, v->GetPosition())) {
        SayBack(v->ModelIndex());
        Away();
    }
    if (g_offered >= 0) {  // the door went up and down while it waits for the answer
        CVehicle* v = GetVehicle(g_offered);
        return v && inside(garage, v->GetPosition()) ? v : nullptr;
    }
    CVehicle* v = GetVehicle(g_lastDriven);
    if (!Offerable(v) || !inside(garage, v->GetPosition())) return nullptr;
    // aircraft in the two hangars only, and the airport's (44, the game keeps nothing in it) is for them alone
    uint8_t type = Field<uint8_t>(garage, 0x4C);  // CGarage::m_nType
    if (IsAircraft(KindOf(v->ModelIndex())) ? type != 44 && type != 45 : type == 44) return nullptr;
    g_offered = std::exchange(g_lastDriven, -1);
    g_offeredMs = NowMs();
    return v;
}

bool CanTune(int slot) {
    CVehicle* v = slot >= 0 && slot == g_out && core::IsPlayerReady() ? OutCar() : nullptr;
    if (!v || !IsAircraft(KindOf(v->ModelIndex()))) return false;
    CPlayerPed* me = FindPlayerPed(0);
    if (me->InVehicle() && me->Vehicle() != v) return false;
    if ((v->Driver() && v->Driver() != me) || (v->GetPosition() - me->GetPosition()).Length() > 40.0f) return false;
    return AtWorkshop(v->GetPosition(), KindOf(v->ModelIndex()) == KIND_HELI);
}
int Colour(int slot, int which) {
    CVehicle* v = CanTune(slot) ? OutCar() : nullptr;
    return v && which >= 0 && which < 2 ? v->Colors()[which] : -1;
}
uint32_t Palette(int i) {
    const uint8_t* c = (const uint8_t*)0xB4E480 + (uintptr_t)std::clamp(i, 0, kColours - 1) * 4;  // CVehicleModelInfo::ms_vehicleColourTable
    return 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
}
bool Paint(int slot, int which, int colour, std::string& error) {
    if (!CanTune(slot) || which < 0 || which > 1 || colour < 0 || colour >= kColours || Colour(slot, which) == colour) return false;
    int32_t& money = PlayerInfos()[0].money;
    if (money < kPaintPrice) {
        error = Format(TR("Не хватает денег: нужно $%d.", "Not enough money: it takes $%d."), kPaintPrice);
        return false;
    }
    money -= kPaintPrice;
    g_paint[which] = colour;
    LOGI("Personal vehicle %d: colour %d is %d", slot + 1, which + 1, colour);
    return true;
}
bool NeedsRepair(int slot) {
    CVehicle* v = CanTune(slot) ? OutCar() : nullptr;
    if (!v) return false;
    VehicleLook look = LookOf(v);
    return v->Health() < 999.0f || std::any_of(std::begin(look.damage), std::end(look.damage), [](uint8_t b) { return b != 0; });
}
bool Repair(int slot, std::string& error) {
    if (!NeedsRepair(slot)) return false;
    int32_t& money = PlayerInfos()[0].money;
    if (money < kRepairPrice) {
        error = Format(TR("Не хватает денег: нужно $%d.", "Not enough money: it takes $%d."), kRepairPrice);
        return false;
    }
    money -= kRepairPrice;
    g_repair = true;
    LOGI("Personal vehicle %d repaired", slot + 1);
    return true;
}

bool SpawnerAllowed() { return Net().Online() && Net().Freeroam(); }

const std::vector<Model>& Models() {
    static std::vector<Model> list;
    if (!list.empty()) return list;
    for (int id = 400; id < ModelCount(); ++id) {
        if (!IsVehicleModel(id)) continue;
        int type = Field<int32_t>(ModelInfoOf(id), 0x3C);  // CVehicleModelInfo::m_nVehicleType
        // trains stand on rails only, the toys are driven from outside
        if (type == VEHICLE_TYPE_TRAIN || id == 441 || id == 464 || id == 465 || id == 501 || id == 564 || id == 594) continue;
        list.push_back({id, NameOf(id), KindOf(id)});
    }
    std::stable_sort(list.begin(), list.end(), [](const Model& a, const Model& b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return list;
}

bool Spawn(int model, std::string& error, bool& quiet) {
    quiet = false;
    if (!SpawnerAllowed() || !IsVehicleModel(model) || !MayCall(error, quiet, true)) return false;
    if (g_coming.slot >= 0 || g_coming.model >= 0) {
        error = TR("Транспорт уже в пути.", "A vehicle is on its way already.");
        return false;
    }
    int evict = -1;
    uint32_t waitMs = 0;
    auto verdict = g_spawnLedger.Admit(
        NowMs(), [](int h) { return GetVehicle(h) != nullptr; }, [](int h) { CVehicle* v = GetVehicle(h); return v && Occupied(v); },
        evict, waitMs);
    if (verdict == freeroam::SpawnLedger::Verdict::Cooldown) {
        error = Format(TR("Подождите %.1f с до следующего транспорта.", "Wait %.1f s for the next vehicle."), waitMs / 1000.0f);
        return false;
    }
    if (verdict == freeroam::SpawnLedger::Verdict::AllBusy) {
        error = Format(TR("Во всех ваших %d машинах из меню кто-то сидит.", "Someone sits in each of your %d vehicles from the menu."),
                       freeroam::kVehicleCap);
        return false;
    }
    g_coming = {};
    g_coming.model = model;
    g_coming.evict = evict;
    g_coming.until = NowMs() + 12000;
    return true;
}

}  // namespace coop::cars
