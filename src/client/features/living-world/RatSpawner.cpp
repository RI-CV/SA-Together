// Rats by the rubbish (RatSpawner.h).
#include "features/living-world/RatSpawner.h"

#include <cmath>
#include <vector>

#include "common/lib/util/Util.h"
#include "features/living-world/AssetLoader.h"
#include "features/living-world/Fauna.h"

namespace coop::living {

namespace {
using namespace game;

constexpr int kBins[] = {1227, 1235, 1264, 1265, 1343, 1344, 1345};  // dumpsters and rubbish bags
constexpr float kScanRange = 35.0f, kNobodyNear = 8.0f, kNotUnderFoot = 12.0f, kFleeFrom = 7.0f, kGone = 25.0f;
constexpr float kLeash = 3.5f;          // how far it wanders from its dumpster
constexpr float kWalk = 1.0f, kRun = 4.5f;  // m/s (the original's 0.035 a frame at 30 fps; a run as a frightened rat)
constexpr float kScale = 0.7f;          // the original's size
constexpr int kMaxRats[] = {0, 3, 6, 9}, kMaxPerBin[] = {0, 1, 2, 3};
constexpr int kChance[] = {0, 12, 18, 25};  // percent per dumpster looked at by day; three times that by night
constexpr uint64_t kBinAgainMs = 120000;

struct Rat {
    CVector pos, dir, home;
    bool moving = false, fleeing = false;
    float phase = 0;    // seconds left of this walk or stop
    float walked = 0;   // since the last turn
    float frameT = 0;   // the two frames' swap
    bool frame2 = false;
    float unseen = 0;
};
std::vector<Rat> g_rats;
struct Looked {
    void* bin;
    uint64_t againMs;
};
std::vector<Looked> g_looked;

bool Night() {
    int h = Ref<uint8_t>(0xB70153);  // CClock::ms_nGameClockHours
    return h >= 21 || h < 5;
}

bool IsBin(int model) {
    for (int m : kBins)
        if (m == model) return true;
    return false;
}

CVector Turned(const CVector& d, float deg) {
    float a = deg * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
    return {d.x * c - d.y * s, d.x * s + d.y * c, 0};
}

CVector RandomDir() {
    float a = FaunaRandF(0, 6.2831853f);
    return {std::cos(a), std::sin(a), 0};
}

bool AheadClear(const Rat& r, float reach) {
    CVector from = r.pos + CVector{0, 0, 0.3f} + r.dir * 0.1f;
    return LineClear(from, from + r.dir * reach, false, true);
}

// The way out: the nearest wall (or dumpster, or object) not toward the threat, else straight away from it. Each of 8
// ways probed at 2, 4, 6 and 8 m; the nearest blocked one wins, the ones most away from the threat first.
CVector FleeWay(const Rat& r, const CVector& threat) {
    CVector away = CVector{r.pos.x - threat.x, r.pos.y - threat.y, 0}.Normalized();
    if (away.z > 0.5f) away = RandomDir();
    CVector best = away;
    float bestScore = 1e9f;
    CVector from = r.pos + CVector{0, 0, 0.3f};
    for (int i = 0; i < 8; ++i) {
        CVector d = Turned(away, i * 45.0f);
        float facing = d.Dot(away);
        if (facing < -0.1f) continue;  // not toward the threat
        for (float len = 2.0f; len <= 8.0f; len += 2.0f)
            if (!LineClear(from, from + d * len, false, true)) {
                if (float score = len - facing * 3.0f; score < bestScore) bestScore = score, best = d;
                break;
            }
    }
    return best;
}

void Spawn(const CVector& binAt, int count) {
    float groundBin;
    if (!GroundAt(binAt, 1.5f, groundBin)) return;
    for (int i = 0; i < count; ++i) {
        CVector d = RandomDir();
        CVector at = binAt + d * FaunaRandF(0.8f, 1.6f);
        float z;
        if (!GroundAt(at, 1.5f, z) || std::fabs(z - groundBin) > 1.0f) continue;
        Rat r;
        r.pos = {at.x, at.y, z};
        r.home = {binAt.x, binAt.y, groundBin};
        r.dir = RandomDir();
        r.moving = FaunaRand() % 2;
        r.phase = FaunaRandF(1.0f, 6.0f);
        g_rats.push_back(r);
    }
}

// one step along its way on the ground; false when it cannot go (a wall, a drop, no ground)
bool Step(Rat& r, float dist) {
    CVector to = r.pos + r.dir * dist;
    float z;
    if (!GroundAt(to, 0.8f, z) || std::fabs(z - r.pos.z) > 0.6f) return false;
    r.pos = {to.x, to.y, z};
    r.walked += dist;
    return true;
}

// false: gone
bool Tick(Rat& r, const CVector& player, float dt) {
    if ((r.pos - player).Length() > kGone) return false;
    r.unseen = OnCamera(r.pos, 0.4f) ? 0.0f : r.unseen + dt;
    if (r.unseen > (r.fleeing ? 0.3f : 10.0f)) return false;
    CVector threat;
    if (!r.fleeing && ThreatWithin(r.pos, kFleeFrom, &threat)) {
        r.fleeing = r.moving = true;
        r.dir = FleeWay(r, threat);
    }
    if (r.fleeing) {
        // along the wall once there: the side more away from the threat
        if (!AheadClear(r, 0.5f) || !Step(r, kRun * dt)) {
            CVector a = Turned(r.dir, 90.0f), b = Turned(r.dir, -90.0f);
            CVector t;
            bool known = ThreatWithin(r.pos, kGone, &t);
            CVector away = known ? (r.pos - t) : r.dir;
            r.dir = a.Dot(away) >= b.Dot(away) ? a : b;
            if (!Step(r, kRun * dt)) r.dir = Turned(r.dir, 180.0f);
        }
    } else {
        r.phase -= dt;
        if (r.phase <= 0) {
            r.moving = !r.moving;
            r.phase = r.moving ? FaunaRandF(5.0f, 15.0f) : FaunaRandF(2.0f, 4.0f);
        }
        if (r.moving) {
            CVector toHome = CVector{r.home.x - r.pos.x, r.home.y - r.pos.y, 0};
            if (toHome.Length() > kLeash && r.dir.Dot(toHome) < 0) r.dir = Turned(toHome.Normalized(), FaunaRandF(-30, 30)), r.walked = 0;
            if (!AheadClear(r, 0.5f) || r.walked > 2.5f || !Step(r, kWalk * dt))
                r.dir = Turned(r.dir, (FaunaRand() % 2 ? 1 : -1) * FaunaRandF(90, 150)), r.walked = 0;
        }
    }
    if (r.moving) {
        r.frameT += dt;
        if (r.frameT >= (r.fleeing ? 0.03f : 0.05f)) r.frameT = 0, r.frame2 = !r.frame2;
    } else {
        r.frame2 = false;
    }
    return true;
}
}  // namespace

void ScanRats(const CVector& player, int level) {
    if (level < 1 || level > 3) return;
    uint64_t now = NowMs();
    for (size_t i = 0; i < g_looked.size();)
        if (now >= g_looked[i].againMs) g_looked.erase(g_looked.begin() + i);
        else ++i;
    CPoolHeader* pool = ObjectPool();
    if (!pool || (int)g_rats.size() >= kMaxRats[level]) return;
    for (int i = 0; i < pool->size && (int)g_rats.size() < kMaxRats[level]; ++i) {
        if (pool->byteMap[i] < 0) continue;
        auto* o = (CObject*)(pool->objects + (size_t)i * kObjectPoolElemSize);
        if (!IsBin(o->ModelIndex()) || o->AreaCode() != 0) continue;
        CVector at = o->GetPosition();
        float d = (at - player).Length();
        if (d > kScanRange || d < kNotUnderFoot || PeopleWithin(at, kNobodyNear) || ThreatWithin(at, kNobodyNear)) continue;
        bool known = false;
        for (const Looked& l : g_looked) known |= l.bin == o;
        if (known) continue;
        g_looked.push_back({o, now + kBinAgainMs});
        int chance = kChance[level] * (Night() ? 3 : 1);
        if ((int)(FaunaRand() % 100) >= chance) continue;
        int n = 1 + (int)(FaunaRand() % kMaxPerBin[level]);
        if (n > kMaxRats[level] - (int)g_rats.size()) n = kMaxRats[level] - (int)g_rats.size();
        Spawn(at, n);
    }
}

void TickRats(const CVector& player) {
    float dt = StepSeconds();
    if (dt <= 0 || g_rats.empty()) return;
    if (dt > 0.1f) dt = 0.1f;  // a long frame: no leap through a wall
    for (size_t i = 0; i < g_rats.size();)
        if (Tick(g_rats[i], player, dt)) ++i;
        else g_rats.erase(g_rats.begin() + i);
}

void DrawRats() {
    void* frames[2] = {CritterClump(RAT_1), CritterClump(RAT_2)};
    for (const Rat& r : g_rats) DrawCritter(frames[r.frame2 && frames[1] ? 1 : 0], r.pos, r.dir, kScale);
}

void DropAllRats() {
    g_rats.clear();
    g_looked.clear();
}

int RatsNow() { return (int)g_rats.size(); }

}  // namespace coop::living
