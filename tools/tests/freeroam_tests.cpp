// The Freeroam mode's rules (src/client/entities/freeroam/FreeroamRules.h) as the game and the Mod Menu use them, the
// wire of its messages, and coop.ini's keys and the migration of 2.0.4's vehicle_spawner (src/common/config/coop-ini).
// Built and run by tools/tests/run_freeroam_tests.py against the release build's common objects.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "common/api/protocol/Protocol.h"
#include "common/config/version/Version.h"
#include "common/config/coop-ini/DefaultIni.h"
#include "common/lib/ini/Ini.h"
#include "entities/car-parts/PartAdjust.h"
#include "entities/freeroam/FreeroamRules.h"

using namespace coop;
namespace fm = coop::freeroam;

static int g_failed = 0, g_checks = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        ++g_checks;                                                      \
        if (!(c)) {                                                      \
            ++g_failed;                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);     \
        }                                                                \
    } while (0)

static Reader ReaderOf(const Writer& w, size_t skip = 0) { return Reader(w.Data() + skip, w.Size() - skip); }

static void MenuAccess() {
    fm::GameNow g;
    CHECK(fm::MenuAccess(g) == fm::Access::Offline);
    g.online = true;
    g.playerReady = true;
    CHECK(fm::MenuAccess(g) == fm::Access::NeedFreeroam);  // the host has the mode off: the menu stays shut
    g.onMission = true;
    CHECK(fm::MenuAccess(g) == fm::Access::NeedFreeroam);  // a mission opens nothing by itself
    g.freeroam = true;
    CHECK(fm::MenuAccess(g) == fm::Access::Open);  // a story mission runs and the menu opens
    g.onMission = false;
    CHECK(fm::MenuAccess(g) == fm::Access::Open);
    g.cutscene = true;
    CHECK(fm::MenuAccess(g) == fm::Access::NotNow);
    g.cutscene = false, g.pauseMenu = true;
    CHECK(fm::MenuAccess(g) == fm::Access::NotNow);
    g.pauseMenu = false, g.playerReady = false;
    CHECK(fm::MenuAccess(g) == fm::Access::NotNow);
    std::printf("menu access: ok\n");
}

static void SpawnerIsFreeroam() {
    // the host's switch rides on 2.0.4's own bytes: no new message, the same protocol
    CHECK(proto::C_FREEROAM == 14);
    CHECK(proto::S_FREEROAM == 38);
    CHECK(kProtocolVersion == 68);
    CHECK(proto::G_FREEROAM == 198 && proto::IsRelayed(proto::G_FREEROAM));
    CHECK(proto::G_FREEROAM != proto::G_PED_PROP);  // 196 is the living world's
    proto::Welcome w;
    w.freeroam = true;
    Writer out(proto::S_WELCOME);
    w.Write(out);
    proto::Welcome back;
    Reader r = ReaderOf(out, 1);
    CHECK(back.Read(r) && back.freeroam);
    // a 2.0.4 server's welcome ends before the byte: Freeroam off
    Writer old(proto::S_WELCOME);
    proto::Welcome none;
    none.Write(old);
    std::vector<uint8_t> cut(old.Data() + 1, old.Data() + old.Size() - 1);
    proto::Welcome older;
    Reader ro(cut.data(), cut.size());
    CHECK(older.Read(ro) && !older.freeroam);
    std::printf("spawner replaced by Freeroam on the wire: ok\n");
}

static void IniKeys(const std::filesystem::path& dir) {
    // the default coop.ini: both keys of the mode, Freeroam off, no spawner
    std::wstring def = (dir / L"default.ini").wstring();
    coopini::WriteDefault(def);
    Ini d;
    CHECK(d.Load(def));
    CHECK(d.GetInt("keys", "mod_menu", 0) == 0x75);  // F6
    CHECK(d.GetInt("keys", "ramp", 0) == 'J');
    CHECK(d.Get("connect", "freeroam", "x") == "0");
    CHECK(d.Get("connect", "vehicle_spawner", "none") == "none");
    CHECK(!coopini::MoveSpawnerToFreeroam(d));

    // 2.0.4's key goes, its value stays
    std::wstring old = (dir / L"old.ini").wstring();
    {
        Ini o;
        o.SetInt("connect", "vehicle_spawner", 1);
        o.SetInt("keys", "chat", 'T');
        CHECK(o.Save(old));
    }
    Ini o;
    CHECK(o.Load(old));
    CHECK(coopini::MoveSpawnerToFreeroam(o));
    CHECK(o.GetBool("connect", "freeroam", false));
    CHECK(o.Get("connect", "vehicle_spawner", "none") == "none");
    CHECK(o.GetInt("keys", "chat", 0) == 'T');
    CHECK(!coopini::MoveSpawnerToFreeroam(o));  // once
    // a freeroam already there is the player's: the old key only goes
    Ini both;
    both.SetInt("connect", "freeroam", 0);
    both.SetInt("connect", "vehicle_spawner", 1);
    CHECK(coopini::MoveSpawnerToFreeroam(both));
    CHECK(!both.GetBool("connect", "freeroam", true));
    CHECK(both.Get("connect", "vehicle_spawner", "none") == "none");

    // the two keys saved and read back, reassigned on the keys page
    int chat = 'T', voice = 'B', passenger = 'G', wheel = 0x79, modMenu = 0x75, ramp = 'J';
    std::vector<int*> keys = {&chat, &voice, &passenger, &wheel, &modMenu, &ramp};
    CHECK(fm::Reassign(keys, 5, 'K') && ramp == 'K');
    CHECK(fm::Reassign(keys, 4, 'T') && modMenu == 'T' && chat == 0x75);  // the chat takes the menu's old key
    CHECK(!fm::Reassign(keys, 4, 0x78) && modMenu == 'T');                // F9 is the mod's window
    CHECK(!fm::Reassign(keys, 4, 0x12) && !fm::Reassign(keys, 4, 0x5B)); // Alt, Windows
    CHECK(fm::Reassign(keys, 5, 0x2E) && ramp == 0);                      // Delete: no key
    CHECK(!fm::Reassign(keys, 9, 'Q'));
    std::set<int> seen;
    for (int* k : keys)
        if (*k) CHECK(seen.insert(*k).second);  // never one key for two actions
    std::wstring saved = (dir / L"keys.ini").wstring();
    Ini k;
    k.SetInt("keys", "mod_menu", modMenu);
    k.SetInt("keys", "ramp", ramp);
    CHECK(k.Save(saved));
    Ini k2;
    CHECK(k2.Load(saved));
    CHECK(k2.GetInt("keys", "mod_menu", -1) == 'T' && k2.GetInt("keys", "ramp", -1) == 0);
    std::printf("coop.ini keys and migration: ok\n");
}

static void GlobalCheats() {
    const uint8_t host = 0, partner = 3;
    CHECK(fm::AcceptGlobal(host, host));
    CHECK(!fm::AcceptGlobal(partner, host));
    CHECK(fm::MayChangeWorld(true) && !fm::MayChangeWorld(false));
    // personal and global apart: no cheat in both, every global one a world cheat of Cheats.cpp's WorldCheat
    const std::set<int> world = {6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 26, 27, 28, 30, 31, 32, 33, 34, 35, 39, 40, 41, 42, 43, 44, 45,
                                 46, 47, 48, 49, 53, 54, 55, 56, 57, 58, 69, 70, 74, 75};
    for (uint8_t id : fm::kGlobalCheats) {
        CHECK(world.count(id));
        CHECK(!fm::IsPersonalCheat(id));
    }
    for (uint8_t id : fm::kPersonalToggles) CHECK(!fm::IsGlobalCheat(id) && !world.count(id));
    for (uint8_t id : fm::kPersonalOnce) CHECK(!fm::IsGlobalCheat(id) && !world.count(id));

    fm::GlobalState s;
    s.on = {11, 48, 74};
    s.gravity = 0.0016f;
    s.clockPaused = true;
    Writer w(proto::G_CHEAT);
    s.Write(w);
    Reader r = ReaderOf(w, 1);
    CHECK(r.U8() == fm::kStateMark);
    fm::GlobalState back;
    CHECK(back.Read(r) && back == s);
    // a personal cheat in the state, a cheat twice, another version: dropped
    for (int bad = 0; bad < 3; ++bad) {
        Writer b(proto::G_CHEAT);
        b.U8(fm::kStateMark);
        b.U8(bad == 2 ? 9 : fm::kStateVersion);
        b.U8(2);
        b.U8(bad == 0 ? 61 : 11);
        b.U8(11);
        b.F32(0.008f);
        b.U8(0);
        Reader br = ReaderOf(b, 2);
        fm::GlobalState x;
        CHECK(!x.Read(br));
    }
    CHECK(fm::SafeGravity(1.0f) == 0.03f && fm::SafeGravity(NAN) == fm::kGravity && fm::SafeGravity(-1) == 0.001f);
    // a partner whose own switches differ comes back to the host's state
    std::vector<uint8_t> partnerOn = {11, 30};
    std::vector<uint8_t> flip = fm::ToSwitch(s, partnerOn);
    CHECK((flip == std::vector<uint8_t>{30, 48, 74}));
    CHECK(fm::ToSwitch(s, s.on).empty());
    // the host's weather and hour
    CHECK(fm::ValidWeather(0) && fm::ValidWeather(22) && !fm::ValidWeather(23) && !fm::ValidWeather(-1));
    CHECK(fm::ValidClock(23, 59) && !fm::ValidClock(24, 0) && !fm::ValidClock(12, 60));
    std::printf("global cheats, weather and hour: host only, replicated: ok\n");
}

static void Vehicles() {
    fm::SpawnLedger l;
    std::set<int> alive, busy;
    auto isAlive = [&](int h) { return alive.count(h) != 0; };
    auto isBusy = [&](int h) { return busy.count(h) != 0; };
    int evict = -2;
    uint32_t wait = 0;
    uint64_t now = 1000;
    for (int h = 1; h <= 3; ++h) {
        CHECK(l.Admit(now, isAlive, isBusy, evict, wait) == fm::SpawnLedger::Verdict::Ok && evict == -1);
        alive.insert(h);
        l.Add(h, now);
        // the cooldown between two
        CHECK(l.Admit(now + 100, isAlive, isBusy, evict, wait) == fm::SpawnLedger::Verdict::Cooldown && wait == fm::kVehicleCooldownMs - 100);
        now += fm::kVehicleCooldownMs;
    }
    // over the cap: the oldest one nobody sits in
    busy.insert(1);
    CHECK(l.Admit(now, isAlive, isBusy, evict, wait) == fm::SpawnLedger::Verdict::Ok && evict == 2);
    alive.erase(2);
    l.Evicted(2);
    alive.insert(4);
    l.Add(4, now);
    CHECK(l.handles.size() == 3);
    now += fm::kVehicleCooldownMs;
    busy = {1, 3, 4};
    CHECK(l.Admit(now, isAlive, isBusy, evict, wait) == fm::SpawnLedger::Verdict::AllBusy);
    // one wrecked or gone by itself makes room
    alive.erase(3);
    CHECK(l.Admit(now, isAlive, isBusy, evict, wait) == fm::SpawnLedger::Verdict::Ok && evict == -1 && l.handles.size() == 2);
    std::printf("vehicles: cap %d, cooldown %u ms, the oldest free one deleted: ok\n", fm::kVehicleCap, fm::kVehicleCooldownMs);
}

static void Ramps() {
    fm::RampLedger l;
    int evicted = 0;
    uint32_t wait = 0;
    uint64_t now = 10000;
    const uint32_t cooldown = fm::kRampCooldownDefault * 1000, life = fm::kRampLifeDefault * 1000;
    std::vector<int> gone;
    for (int i = 0; i < fm::kRampCap; ++i) {
        CHECK(l.Admit(now, cooldown, evicted, wait) && evicted == -1);
        l.Add(l.NextSlot(), 100 + i, now, life, gone);
        CHECK(!l.Admit(now + 1000, cooldown, evicted, wait) && wait == cooldown - 1000);
        now += cooldown;
    }
    CHECK(gone.empty() && (int)l.ramps.size() == fm::kRampCap);
    CHECK(l.Admit(now, cooldown, evicted, wait) && evicted == 0);  // the oldest goes for the sixth
    CHECK(l.Remove((uint8_t)evicted, gone) && gone == std::vector<int>{100});
    l.Add(l.NextSlot(), 105, now, life, gone);
    CHECK((int)l.ramps.size() == fm::kRampCap);
    // another game's ledger over the cap (a sender that never removed): the oldest goes there too
    fm::RampLedger theirs;
    std::vector<int> g2;
    for (int i = 0; i < 9; ++i) theirs.Add((uint8_t)i, i, 0, life, g2);
    CHECK((int)theirs.ramps.size() == fm::kRampCap && g2.size() == 4);
    // a slot told again replaces its ramp
    g2.clear();
    theirs.Add(8, 77, 0, life, g2);
    CHECK(g2 == std::vector<int>{8} && (int)theirs.ramps.size() == fm::kRampCap);
    // each goes at its time; the session's end takes them all
    std::vector<int> expired = l.Expire(now + life - 1);
    CHECK(!expired.empty());
    std::vector<int> rest = l.Clear();
    CHECK(l.ramps.empty() && expired.size() + rest.size() == (size_t)fm::kRampCap);
    // slots wrap below 255
    fm::RampLedger s;
    s.next = 254;
    CHECK(s.NextSlot() == 254 && s.NextSlot() == 0);

    // the wire: only the game's own jumps, on the map, with a life in the limits
    fm::RampAdd a;
    a.slot = 7, a.model = 1655, a.x = 2495, a.y = -1668, a.z = 12.5f, a.heading = 1.2f, a.lifeS = 45;
    Writer w(proto::G_FREEROAM);
    a.Write(w);
    Reader r = ReaderOf(w, 2);
    fm::RampAdd b;
    CHECK(b.Read(r) && b.slot == 7 && b.model == 1655 && b.lifeS == 45 && std::fabs(b.heading - 1.2f) < 1e-6f);
    auto bad = [&](auto change) {
        fm::RampAdd x = a;
        change(x);
        Writer bw(proto::G_FREEROAM);
        x.Write(bw);
        Reader br = ReaderOf(bw, 2);
        fm::RampAdd y;
        return !y.Read(br);
    };
    CHECK(bad([](fm::RampAdd& x) { x.model = 400; }));  // a car is no ramp
    CHECK(bad([](fm::RampAdd& x) { x.x = 90000; }));
    CHECK(bad([](fm::RampAdd& x) { x.lifeS = 5; }));
    CHECK(bad([](fm::RampAdd& x) { x.lifeS = 999; }));
    CHECK(bad([](fm::RampAdd& x) { x.slot = 255; }));
    CHECK(bad([](fm::RampAdd& x) { x.heading = 500.0f; }));
    {  // NaN never comes in: the reader makes it 0 (common/lib/buffer), a ramp facing north
        fm::RampAdd x = a;
        x.heading = NAN, x.x = INFINITY;
        Writer nw(proto::G_FREEROAM);
        x.Write(nw);
        Reader nr = ReaderOf(nw, 2);
        fm::RampAdd y;
        CHECK(y.Read(nr) && y.heading == 0.0f && y.x == 0.0f);
    }
    CHECK(fm::AcceptRamp(2, 0) && !fm::AcceptRamp(0, 0));
    // ahead of the vehicle, farther the faster, never behind
    const fm::RampModel& m = fm::RampAt(0);
    fm::Spot still = fm::RampSpot(0, 0, 0, 0, 0, m), fast = fm::RampSpot(0, 0, 0, 0, 40, m), back = fm::RampSpot(0, 0, 0, 0, -30, m);
    CHECK(std::fabs(still.y - m.ahead) < 1e-4f && std::fabs(still.x) < 1e-4f);
    CHECK(fast.y > still.y && std::fabs(fast.y - (m.ahead + 60)) < 1e-3f);
    CHECK(std::fabs(back.y - still.y) < 1e-4f);
    fm::Spot east = fm::RampSpot(0, 0, 0, -1.5707963f, 0, m);  // heading -90 degrees faces +x
    CHECK(east.x > m.ahead - 0.01f && std::fabs(east.y) < 1e-3f);
    CHECK(&fm::RampAt(99) == &fm::kRamps[0]);
    std::printf("ramps: cap %d, cooldown %d..%d s, life %d..%d s, cleanup: ok\n", fm::kRampCap, fm::kRampCooldownMin, fm::kRampCooldownMax,
                fm::kRampLifeMin, fm::kRampLifeMax);
}

static void Teleports() {
    int groups[fm::PLACE_GROUPS] = {};
    for (const fm::Place& p : fm::kPlaces) {
        CHECK(fm::ValidPlace(p));
        CHECK(p.group != fm::PLACE_MAP || p.area == 0);  // the map's places are outdoors
        CHECK(p.group == fm::PLACE_MAP || p.area > 0);
        ++groups[p.group];
    }
    for (int g = 0; g < fm::PLACE_GROUPS; ++g) CHECK(groups[g] >= 5);
    fm::Place bad = fm::kPlaces[0];
    bad.area = 19;
    CHECK(!fm::ValidPlace(bad));
    bad.area = -1;
    CHECK(!fm::ValidPlace(bad));
    bad = fm::kPlaces[0], bad.z = -80;
    CHECK(!fm::ValidPlace(bad));

    fm::SafeTracker t;
    t.Note(1000, true, true, true, 1, 2, 3, 0, 0);  // in a vehicle: no
    CHECK(!t.spot.valid);
    t.Note(1000, true, false, false, 1, 2, 3, 0, 0);  // in the air: no
    t.Note(1000, false, true, false, 1, 2, 3, 0, 0);  // dead: no
    CHECK(!t.spot.valid);
    t.Note(1000, true, true, false, 1, 2, 3, 90, 0);
    CHECK(t.spot.valid && t.spot.x == 1);
    t.Note(1200, true, true, false, 5, 5, 5, 0, 0);  // not twice in half a second
    CHECK(t.spot.x == 1);

    const fm::Place& cj = fm::kPlaces[14];  // an interior
    fm::TeleportGuard g;
    CHECK(!g.Start(fm::SafeSpot{}, cj, 0));  // no safe spot to come back to: refused
    CHECK(g.Start(t.spot, cj, 0) && g.Busy());
    CHECK(g.Step(0, false, 0, 0, 0) == fm::TeleportGuard::Do::Place);
    CHECK(g.Step(100, false, 0, cj.z, cj.area) == fm::TeleportGuard::Do::Nothing);
    CHECK(g.Step(3200, false, 0, cj.z, cj.area) == fm::TeleportGuard::Do::Return);  // no ground loaded in time: back
    CHECK(!g.Busy() && g.Now() == fm::TeleportGuard::Phase::Returned && g.From().x == 1);
    // falling through: back at once
    CHECK(g.Start(t.spot, cj, 0));
    g.Step(0, true, cj.z - 1, cj.z, cj.area);
    CHECK(g.Step(50, true, cj.z - 1, cj.z - 20, cj.area) == fm::TeleportGuard::Do::Return);
    // the wrong interior seen: never done
    CHECK(g.Start(t.spot, cj, 0));
    g.Step(0, true, cj.z - 1, cj.z, cj.area);
    CHECK(g.Step(600, true, cj.z - 1, cj.z, 0) == fm::TeleportGuard::Do::Nothing);
    // standing on the place's ground half a second: done
    CHECK(g.Start(t.spot, cj, 0));
    g.Step(0, true, cj.z - 1, cj.z, cj.area);
    CHECK(g.Step(100, true, cj.z - 1, cj.z, cj.area) == fm::TeleportGuard::Do::Nothing);
    CHECK(g.Step(700, true, cj.z - 1, cj.z, cj.area) == fm::TeleportGuard::Do::Finish && g.Now() == fm::TeleportGuard::Phase::Done);
    // the stadiums are the interiors a vehicle comes into: by place and number, the motel (15 as well) and the street are not
    CHECK(fm::VehicleInterior(14, -1464.5f, 1557.7f) && fm::VehicleInterior(15, -1398.1f, 937.6f) && fm::VehicleInterior(7, -1266.6f, -216.3f) && fm::VehicleInterior(7, -1398.1f, -217.0f));
    CHECK(fm::VehicleInterior(4, -1320.9f, -602.4f) && fm::VehicleInterior(16, -1396.5f, 1245.8f));
    CHECK(!fm::VehicleInterior(15, 2214.4f, -1150.5f) && !fm::VehicleInterior(3, 2496.0f, -1693.9f) && !fm::VehicleInterior(0, -1405.0f, 1000.0f));
    std::printf("teleports: %d places, interior ids checked, back to the last safe spot: ok\n", fm::kPlaceCount);
}

static void Tuning() {
    std::set<int> all;
    size_t total = 0;
    for (const fm::PartList& l : fm::Parts()) {
        CHECK(l.group < fm::PART_GROUPS);
        for (uint16_t id : l.ids) {
            CHECK(id >= fm::kFirstPart && id <= fm::kLastPart);
            CHECK(fm::GroupOf(id) == l.group);
            all.insert(id);
            ++total;
        }
    }
    CHECK(total == 171 && all.size() == 171);  // the parts a player picks, each once
    // the right halves go on with their left one (the game's links): never picked, in the left one's group
    std::set<int> halves;
    for (const auto& l : fm::kLinkedParts) {
        CHECK(all.count(l[0]) && !all.count(l[1]));
        CHECK(fm::LeftHalfOf(l[1]) == l[0] && fm::LeftHalfOf(l[0]) == l[0]);
        CHECK(fm::GroupOf(l[1]) == fm::GroupOf(l[0]) && fm::GroupOf(l[0]) >= 0);
        halves.insert(l[1]);
    }
    CHECK(halves.size() == 23);
    for (int id = fm::kFirstPart; id <= fm::kLastPart; ++id) CHECK(all.count(id) + halves.count(id) == 1);  // all 194
    CHECK(fm::GroupOf(999) == -1 && fm::GroupOf(1194) == -1 && fm::GroupOf(-5) == -1);
    // each part a name as the mod shops give it: a text key of the game's (at most 7 letters), the car it was made for
    std::set<int> named;
    const std::set<int> makers = {0, 534, 535, 536, 558, 559, 560, 561, 562, 565, 567, 575, 576};
    for (const fm::PartName& n : fm::kPartNames) {
        CHECK(named.insert(n.id).second && all.count(n.id));
        CHECK(std::strlen(n.key) <= 7 && makers.count(n.car));
        CHECK(fm::NameOfPart(n.id) == &n);
        bool shopName = std::strlen(n.key) > 0;
        CHECK(shopName || n.id == 1111 || n.id == 1112);  // the Slamvan's two hood ornaments: no shop sells them
    }
    CHECK(named.size() == all.size() && !fm::NameOfPart(1017) && !fm::NameOfPart(999));
    CHECK(std::strcmp(fm::NameOfPart(1010)->key, "BMBTN") == 0 && fm::NameOfPart(1028)->car == 560);  // 10x Nitrous, Sultan's
    // on any car, and only a car; never an id out of the game's parts
    CHECK(fm::PartAllowed(1010, fm::kVehicleAutomobile, 411));  // nitro on an Infernus
    CHECK(fm::PartAllowed(1087, fm::kVehicleAutomobile, 560));
    CHECK(!fm::PartAllowed(1010, 9, 522));   // a bike
    CHECK(!fm::PartAllowed(1010, 5, 446));   // a boat
    CHECK(!fm::PartAllowed(1010, 0, 441));   // the RC Bandit
    CHECK(!fm::PartAllowed(999, 0, 411) && !fm::PartAllowed(1194, 0, 411) && !fm::PartAllowed(65535, 0, 411));
    CHECK(fm::ShowPart(1010, true, 9, 522));   // a shop's own part on its copy
    CHECK(fm::ShowPart(1010, false, 0, 411));  // the menu's on a car
    CHECK(!fm::ShowPart(1010, false, 9, 522) && !fm::ShowPart(2000, true, 0, 411));
    for (int c = -300; c < 300; ++c) {
        int n = fm::StepColour(c, 1), p = fm::StepColour(c, -1);
        CHECK(n >= 0 && n < fm::kCarColours && p >= 0 && p < fm::kCarColours);
    }
    CHECK(fm::StepColour(126, 1) == 0 && fm::StepColour(0, -1) == 126);
    CHECK(fm::StepPaintjob(-1, 1) == 0 && fm::StepPaintjob(2, 1) == -1 && fm::StepPaintjob(-1, -1) == 2 && fm::StepPaintjob(0, -1) == -1);
    CHECK(fm::DirtLevel(-1.0f) == 0 && fm::DirtLevel(NAN) == 0 && fm::DirtLevel(7.9f) == 7 && fm::DirtLevel(1e9f) == 15);
    CHECK(fm::CleanPercent(0) == 100 && fm::CleanPercent(fm::kMaxDirt) == 0);
    for (int d = 1; d <= fm::kMaxDirt; ++d) CHECK(fm::CleanPercent(d) < fm::CleanPercent(d - 1) && fm::DirtLevel((float)d) == d);
    std::printf("tuning: 194 parts (171 to pick, 23 right halves) in %d groups, named, safe ids only: ok\n", (int)fm::PART_GROUPS);
}

static void PerPlayer() {
    const uint8_t host = 0, me = 4, other = 6;
    CHECK(fm::AcceptTargeted(host, host, me, me));
    CHECK(!fm::AcceptTargeted(other, host, me, me));  // a partner heals nobody else
    CHECK(!fm::AcceptTargeted(host, host, other, me));  // only the one named
    fm::Targeted t{fm::OP_WANTED, me, 6};
    Writer w(proto::G_FREEROAM);
    t.Write(w);
    Reader r = ReaderOf(w, 1);
    uint8_t op = r.U8();
    fm::Targeted back;
    CHECK(back.Read(op, r) && back.to == me && back.value == 6);
    Writer w7(proto::G_FREEROAM);
    fm::Targeted{fm::OP_WANTED, me, 7}.Write(w7);
    Reader r7 = ReaderOf(w7, 1);
    op = r7.U8();
    CHECK(!back.Read(op, r7));  // past six stars
    CHECK(fm::StepStars(6, 1) == 6 && fm::StepStars(0, -1) == 0 && fm::StepStars(2, 1) == 3);
    // density: ours on top of what the mission wrote
    fm::DensityScale d;
    d.percent = 50;
    float v = d.Apply(1.0f);
    CHECK(std::fabs(v - 0.5f) < 1e-6f && d.Base(v) == 1.0f);
    CHECK(d.Apply(v) == v);  // ours again: the base stays
    v = d.Apply(0.2f);       // a mission emptied the street
    CHECK(std::fabs(v - 0.1f) < 1e-6f && std::fabs(d.Base(v) - 0.2f) < 1e-6f);
    CHECK(fm::NextDensity(200, 1) == 200 && fm::NextDensity(0, -1) == 0 && fm::NextDensity(100, 1) == 150 && fm::NextDensity(33, 0) == 100);
    // spectating a copy in our game, the free camera on a leash
    CHECK(fm::MaySpectate(true, 100, true, false));
    CHECK(!fm::MaySpectate(false, 10, true, false) && !fm::MaySpectate(true, 300, true, false) && !fm::MaySpectate(true, 10, false, false) &&
          !fm::MaySpectate(true, 10, true, true));
    fm::FreeCam c;
    for (int i = 0; i < 1000; ++i) c.Step(1, 0, 1, 0, 0.05f, 0.1f, true, 0, 0, 0);
    CHECK(std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z) <= fm::kFreeCamRange + 0.01f);
    CHECK(c.pitch <= 1.4f + 1e-6f);
    float lx, ly, lz;
    fm::FreeCam f;
    f.LookAt(lx, ly, lz);
    CHECK(std::fabs(lx) < 1e-4f && ly > 4.9f);  // heading 0 looks along +y
    // CJ's figures and weapons
    for (const fm::Stat& s : fm::kStats) CHECK(fm::StatIndexValid(s.id, s.integer) && s.group < 4);
    CHECK(!fm::StatIndexValid(82, false) && !fm::StatIndexValid(119, true) && !fm::StatIndexValid(343, true));
    CHECK(fm::StepStat(1000, 1) == 1000 && fm::StepStat(0, -1) == 0 && fm::StepStat(480, 1) == 550);
    std::set<int> types;
    for (const fm::WeaponGroup& g : fm::kWeaponGroups) {
        CHECK(g.count <= 9);
        for (int i = 0; i < g.count; ++i) CHECK(fm::ValidWeapon(g.types[i]) && types.insert(g.types[i]).second);
    }
    CHECK(!fm::ValidWeapon(0) && !fm::ValidWeapon(19) && !fm::ValidWeapon(21) && !fm::ValidWeapon(47));
    CHECK(fm::WholeWeapon(4) && fm::WholeWeapon(46) && !fm::WholeWeapon(31) && fm::SafeAmmo(0) == 1 && fm::SafeAmmo(1 << 30) == fm::kMaxAmmo);
    std::printf("per player: heal and stars from the host, density, spectator, free camera, stats, weapons: ok\n");
}

// a part moved, turned and resized on its car (2.2.0): the limits, and a pair's right half the mirror image of its left one
static void PartAdjust() {
    namespace cp = coop::carparts;
    cp::Adjust wild;
    wild.move[0] = 9.0f, wild.move[1] = NAN, wild.move[2] = -9.0f;
    wild.turn[0] = 999.0f, wild.turn[2] = -INFINITY;
    wild.size[0] = 50.0f, wild.size[1] = NAN, wild.size[2] = 0.0f;
    cp::Adjust safe = wild.Safe();
    CHECK(safe.move[0] == cp::kMaxMove && safe.move[1] == 0.0f && safe.move[2] == -cp::kMaxMove);
    CHECK(safe.turn[0] == cp::kMaxTurn && safe.turn[2] == 0.0f);
    CHECK(safe.size[0] == cp::kMaxSize && safe.size[1] == 1.0f && safe.size[2] == cp::kMinSize && cp::Adjust{}.None() && !safe.None());

    auto at = [](const cp::Pose& p, const float (&v)[3], int i) {
        return v[0] * p.axis[0][i] + v[1] * p.axis[1][i] + v[2] * p.axis[2][i] + p.pos[i];
    };
    cp::Pose left;  // hangs turned, as some places of the game's cars do
    const float hang[3] = {10, -20, 35};
    for (auto& axis : left.axis) cp::Turn(axis, hang);
    left.pos[0] = -0.9f, left.pos[1] = 0.3f, left.pos[2] = -0.2f;
    cp::Pose same = cp::Place(left, {});
    CHECK(!std::memcmp(&same, &left, sizeof same));  // not moved: exactly where the game had it
    cp::Pose right = left;  // the mirror image through x = 0, of a shape that is itself mirrored (its own x turned round)
    right.pos[0] = -left.pos[0];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) right.axis[r][c] = left.axis[r][c] * ((r == 0) != (c == 0) ? -1.0f : 1.0f);
    cp::Adjust a;
    a.move[0] = -0.1f, a.move[1] = 0.2f, a.move[2] = 0.05f;
    a.turn[0] = 15, a.turn[1] = -25, a.turn[2] = 40;
    std::fill(std::begin(a.size), std::end(a.size), 1.5f);
    CHECK(a.Mirrored().Mirrored() == a);
    cp::Pose l = cp::Place(left, a), r = cp::Place(right, a.Mirrored());
    const float points[][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.3f, -0.7f, 0.2f}};
    for (const auto& v : points) {
        const float other[3] = {-v[0], v[1], v[2]};
        CHECK(std::fabs(at(l, v, 0) + at(r, other, 0)) < 1e-5f);
        CHECK(std::fabs(at(l, v, 1) - at(r, other, 1)) < 1e-5f && std::fabs(at(l, v, 2) - at(r, other, 2)) < 1e-5f);
    }
    cp::Adjust wide = a;  // stretched another way on each axis: the pair still is one
    wide.size[0] = 3.0f, wide.size[1] = 0.5f, wide.size[2] = 1.2f;
    cp::Pose wl = cp::Place(left, wide), wr = cp::Place(right, wide.Mirrored());
    for (const auto& v : points) {
        const float other[3] = {-v[0], v[1], v[2]};
        CHECK(std::fabs(at(wl, v, 0) + at(wr, other, 0)) < 1e-5f);
        CHECK(std::fabs(at(wl, v, 1) - at(wr, other, 1)) < 1e-5f && std::fabs(at(wl, v, 2) - at(wr, other, 2)) < 1e-5f);
    }
    cp::Adjust only;  // not turned: along the car's axes, whichever way the part hangs
    only.size[1] = 2.0f;
    cp::Pose longer = cp::Place(left, only);
    for (const auto& v : points)
        for (int i = 0; i < 3; ++i)
            CHECK(std::fabs((at(longer, v, i) - left.pos[i]) - (at(left, v, i) - left.pos[i]) * (i == 1 ? 2.0f : 1.0f)) < 1e-5f);
    // a wheel, stretched: however far it rolled its outline is the same, and steered it is the same shape turned
    cp::Adjust oval;
    oval.size[0] = 3.0f, oval.size[1] = 2.0f, oval.size[2] = 0.5f;
    for (float steer : {0.0f, 30.0f, -35.0f, 180.0f, 205.0f})
        for (float roll : {0.0f, 40.0f, 90.0f, 250.0f}) {
            cp::Pose w;
            const float turned[3] = {roll, 0, steer};
            for (auto& axis : w.axis) cp::Turn(axis, turned);
            cp::Pose o = cp::Place(w, oval, {0, 0, 0}, true);
            float c = std::cos(steer * 3.14159265f / 180), s = std::sin(steer * 3.14159265f / 180);
            for (int i = 0; i < 8; ++i) {  // points of its rim
                float t = i * 0.785398f;
                const float rim[3] = {0, std::cos(t), std::sin(t)}, axle[3] = {1, 0, 0};
                float along = -at(o, rim, 0) * s + at(o, rim, 1) * c;
                CHECK(std::fabs(at(o, rim, 0) * c + at(o, rim, 1) * s) < 1e-5f);  // in the wheel's own plane
                CHECK(std::fabs(along * along / 4.0f + at(o, rim, 2) * at(o, rim, 2) / 0.25f - 1.0f) < 1e-4f);
                CHECK(std::fabs(at(o, axle, 0) - 3.0f * c) < 1e-5f && std::fabs(at(o, axle, 1) - 3.0f * s) < 1e-5f);
            }
        }
    for (int i = 0; i < 3; ++i) {  // its size on every axis, still square
        const float* u = l.axis[i];
        const float* w = l.axis[(i + 1) % 3];
        CHECK(std::fabs(std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]) - 1.5f) < 1e-5f);
        CHECK(std::fabs(u[0] * w[0] + u[1] * w[1] + u[2] * w[2]) < 1e-5f);
    }
    // a part between the car's frame and its drawing: placed from a frame turned, sized and moved, it comes where it should
    cp::Pose wheel;
    const float rolled[3] = {130, 0, 25};
    for (auto& axis : wheel.axis) {
        cp::Turn(axis, rolled);
        for (float& v : axis) v *= 0.8f;
    }
    wheel.pos[0] = 0.8f, wheel.pos[1] = 1.4f, wheel.pos[2] = -0.3f;
    cp::Pose child, want = cp::Place(wheel, a), flat;
    CHECK(cp::ChildAt(want, wheel, child));
    cp::Pose back = cp::Within(child, wheel);
    for (int i = 0; i < 3; ++i) {
        CHECK(std::fabs(back.pos[i] - want.pos[i]) < 1e-5f);
        for (int j = 0; j < 3; ++j) CHECK(std::fabs(back.axis[i][j] - want.axis[i][j]) < 1e-5f);
    }
    const float middle[3] = {0.4f, -2.1f, 0.1f};  // turned and grown about its middle: only the move moves that
    cp::Pose grown = cp::Place(wheel, a, middle);
    for (int i = 0; i < 3; ++i) CHECK(std::fabs(at(grown, middle, i) - at(wheel, middle, i) - a.move[i]) < 1e-5f);
    for (auto& axis : flat.axis) axis[2] = 0.0f;
    CHECK(!cp::ChildAt(want, flat, child));
    // the menu's rows: whole steps, there and back to exactly nothing, the limits, a turn all the way round
    for (int v = 0; v < cp::VALUES; ++v)
        for (bool big : {false, true}) {
            cp::Adjust m;
            for (int i = 0; i < 4; ++i) m = cp::Stepped(m, (cp::Value)v, 1, big);
            CHECK(!m.None() && cp::Shown(m, (cp::Value)v) > cp::Shown({}, (cp::Value)v));
            for (int i = 0; i < 4; ++i) m = cp::Stepped(m, (cp::Value)v, -1, big);
            CHECK(m.None());
            for (int i = 0; i < 400; ++i) {
                m = cp::Stepped(m, (cp::Value)v, i % 7 ? 1 : -1, big);
                CHECK(m == m.Safe());
            }
            CHECK(cp::With(m, (cp::Value)v, cp::Shown({}, (cp::Value)v)).None());
        }
    cp::Adjust edge;
    for (int i = 0; i < 260; ++i) edge = cp::Stepped(edge, cp::MOVE_Z, 1, false), edge = cp::Stepped(edge, cp::SIZE_X, -1, false);
    CHECK(cp::Shown(edge, cp::MOVE_Z) == 250 && cp::Shown(edge, cp::SIZE_X) == 20 && cp::Shown(edge, cp::SIZE_Y) == 100);
    for (int i = 0; i < 60; ++i) edge = cp::Stepped(edge, cp::SIZE_X, 1, true);
    CHECK(cp::Shown(edge, cp::SIZE_X) == 500 && cp::Shown(edge, cp::SIZE_Z) == 100);
    auto sizes = [](const cp::Adjust& s, int x, int y, int z) {
        return cp::Shown(s, cp::SIZE_X) == x && cp::Shown(s, cp::SIZE_Y) == y && cp::Shown(s, cp::SIZE_Z) == z;
    };
    CHECK(cp::Resized(edge, 1, true) == edge && sizes(cp::Resized(edge, -1, true), 490, 90, 90));  // all at once, the stretch kept
    cp::Adjust whole = cp::With({}, cp::SIZE_Y, 130);
    for (int i = 0; i < 50; ++i) whole = cp::Resized(whole, 1, true);
    CHECK(sizes(whole, 470, 500, 470));
    for (int i = 0; i < 500; ++i) whole = cp::Resized(whole, -1, false);
    CHECK(sizes(whole, 20, 50, 20));
    CHECK(cp::Shown(cp::Stepped(cp::With({}, cp::TURN_Z, 180), cp::TURN_Z, 1, false), cp::TURN_Z) == -179);
    CHECK(cp::Shown(cp::Stepped(cp::With({}, cp::TURN_Z, -179), cp::TURN_Z, -1, false), cp::TURN_Z) == 180);
    // to the other games: at the end of the car's look, only for parts on the car, in the limits
    int16_t on[cp::kCarParts];
    std::fill(std::begin(on), std::end(on), (int16_t)-1);
    on[0] = 1138, on[3] = 1026;
    cp::Adjust spoiler = cp::With(cp::With({}, cp::MOVE_Z, 250), cp::TURN_X, -37), skirt = cp::With(cp::With({}, cp::MOVE_X, -8), cp::SIZE_X, 133);
    skirt = cp::With(skirt, cp::SIZE_Z, 45);
    const cp::Adjusted all{{1138, spoiler}, {1026, skirt}};
    Writer w(proto::G_VEH_STATUS);
    cp::WriteAdjusted(w, all);
    CHECK(w.Size() == 1 + 1 + 2 * 20);
    cp::Adjusted got;
    Reader rd = ReaderOf(w, 1);
    CHECK(cp::ReadAdjusted(rd, on, got) && got == all && rd.Remaining() == 0);  // exactly the owner's, to the last bit
    on[3] = -1;
    rd = ReaderOf(w, 1);
    CHECK(cp::ReadAdjusted(rd, on, got) && got.size() == 1 && got.count(1138));
    // kept with a personal vehicle (vehicles.ini)
    on[3] = 1026;
    std::string text = cp::AdjustedText(560, all);
    CHECK(text == "560;1026 -8 0 0 0 0 0 133 100 45;1138 0 0 250 -37 0 0 100 100 100" && cp::AdjustedText(560, {}).empty());
    CHECK(cp::AdjustedFrom(text, 560, on) == all);
    CHECK(cp::AdjustedFrom(text, 562, on).empty() && cp::AdjustedFrom("", 560, on).empty());  // another car in its place
    on[3] = -1;
    CHECK(cp::AdjustedFrom(text, 560, on).size() == 1);
    CHECK(cp::AdjustedFrom("560;1138 1 2;x;;1138 0 0 99999 0 0 0 100", 560, on)[1138].move[2] == cp::kMaxMove);
    CHECK(cp::AdjustedFrom("560;1138 1 2 3 4 5 6;nonsense", 560, on).empty());
    on[3] = 1026;  // kept before a part could be stretched: its one size is all three
    cp::Adjusted first = cp::AdjustedFrom("560;1026 0 97 12 -2 0 0 113;1138 -203 -68 0 0 0 0 94", 560, on);
    CHECK(first.size() == 2 && sizes(first[1026], 113, 113, 113) && sizes(first[1138], 94, 94, 94) && cp::Shown(first[1138], cp::MOVE_X) == -203);
    CHECK(cp::AdjustedFrom(cp::AdjustedText(560, first), 560, on) == first);
    on[3] = -1;
    got = all;
    Reader older(w.Data(), 0);  // a game before 2.2.0 drives it: what was there stays, but for a part taken off
    CHECK(cp::ReadAdjusted(older, on, got) && got.size() == 1 && got[1138] == spoiler);
    for (size_t cut = 2; cut < w.Size(); ++cut) {
        Reader shorter(w.Data() + 1, cut - 1);
        CHECK(!cp::ReadAdjusted(shorter, on, got) && got.empty());
    }
    Writer none(proto::G_VEH_STATUS), many(proto::G_VEH_STATUS), far(proto::G_VEH_STATUS);
    cp::WriteAdjusted(none, {});
    rd = ReaderOf(none, 1);
    CHECK(none.Size() == 2 && cp::ReadAdjusted(rd, on, got) && got.empty());
    many.U8(cp::kCarParts + 1);
    rd = ReaderOf(many, 1);
    CHECK(!cp::ReadAdjusted(rd, on, got));
    far.U8(1), far.U16(1138);
    for (int v = 0; v < cp::VALUES; ++v) far.I16(v % 2 ? 32767 : -32768);
    rd = ReaderOf(far, 1);
    CHECK(cp::ReadAdjusted(rd, on, got) && got.size() == 1 && got[1138] == got[1138].Safe() && got[1138].size[0] == cp::kMinSize && got[1138].size[1] == cp::kMaxSize);
    std::printf("workshop: a part moved, turned and resized, its pair mirrored: ok\n");
}

int main(int argc, char** argv) {
    std::filesystem::path dir = argc > 1 ? argv[1] : ".";
    MenuAccess();
    SpawnerIsFreeroam();
    IniKeys(dir);
    GlobalCheats();
    Vehicles();
    Ramps();
    Teleports();
    Tuning();
    PartAdjust();
    PerPlayer();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
