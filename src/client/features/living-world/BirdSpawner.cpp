// Flocks of birds on open ground (BirdSpawner.h).
#include "features/living-world/BirdSpawner.h"

#include <cmath>
#include <vector>

#include "common/lib/util/Util.h"
#include "features/living-world/AssetLoader.h"
#include "features/living-world/Fauna.h"

namespace coop::living {

namespace {
using namespace game;

constexpr float kNearest = 20.0f, kFarthest = 40.0f;  // where a flock lands, from our player
constexpr float kOpenAround = 5.0f, kOpenSky = 25.0f, kNobodyNear = 4.0f, kNoThreatNear = 15.0f;
constexpr float kStartle = 9.0f, kShotHeard = 40.0f;
constexpr float kGoneFlying = 45.0f, kGoneSitting = 55.0f;
constexpr float kSteep = 2.0f;  // climbed this high, a bird flies through what stands in its way
constexpr float kSitScale = 1.3f, kFlyScale = 1.1f, kSitAbove = 0.1f;  // the original's
constexpr int kMaxBirds[] = {0, 4, 7, 10};
constexpr uint64_t kFlockGapMs[] = {0, 25000, 15000, 8000};

struct Bird {
    int flock;
    CVector pos, dir;  // dir: where its head points (the model looks along -Y)
    bool flying = false;
    float wait = 0;     // flying: before it takes off; sitting: left of this idle or peck
    bool pecking = false;
    float frameT = 0;
    int frame = 0;      // sitting: 0 1 2 1 while it pecks; flying: 0 1 2
    float baseZ = 0;    // where it took off
};
std::vector<Bird> g_birds;
int g_flocks = 0;
uint64_t g_lastFlockMs = 0;

bool Daytime() {
    int h = Ref<uint8_t>(0xB70153);  // CClock::ms_nGameClockHours
    return h >= 6 && h <= 20;
}
bool Raining() {  // as PedAmbientBehavior: LA's and the countryside's rain
    int16_t w = Ref<float>(0xC8130C) < 0.5f ? Ref<int16_t>(0xC81320) : Ref<int16_t>(0xC8131C);  // CWeather: Old, New
    return w == 8 || w == 16;
}

CVector Turned(const CVector& d, float deg) {
    float a = deg * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
    return {d.x * c - d.y * s, d.x * s + d.y * c, 0};
}
CVector RandomDir() {
    float a = FaunaRandF(0, 6.2831853f);
    return {std::cos(a), std::sin(a), 0};
}

bool OnWater(const CVector& at, float ground) {
    float level = 0;
    // CWaterLevel::GetWaterLevelNoWaves(x, y, z, level, unused, unused)
    return Call<0x6E8580, bool>(at.x, at.y, at.z, &level, (float*)nullptr, (float*)nullptr) && level > ground - 0.2f;
}

// open ground: the sky clear above (no roof, no tree), nothing within 5 m around at a bird's height
bool OpenGround(const CVector& g) {
    CVector low = g + CVector{0, 0, 0.6f};
    if (!LineClear(g + CVector{0, 0, 0.3f}, g + CVector{0, 0, kOpenSky}, false, true)) return false;
    for (int i = 0; i < 4; ++i)
        if (!LineClear(low, low + Turned({1, 0, 0}, i * 90.0f + 45.0f) * kOpenAround, true, true)) return false;
    return true;
}

bool TryFlock(const CVector& player, int room) {
    for (int tries = 0; tries < 3; ++tries) {
        CVector at = player + RandomDir() * FaunaRandF(kNearest, kFarthest);
        at.z = player.z;
        float z;
        if (!GroundAt(at, 3.0f, z) || std::fabs(z - player.z) > 4.0f) continue;
        CVector g{at.x, at.y, z};
        if (OnCamera(g, 1.0f) && (g - player).Length() < 28.0f) continue;  // not landing right under the eyes
        if (OnWater(g, z) || PeopleWithin(g, kNobodyNear) || ThreatWithin(g, kNoThreatNear) || !OpenGround(g)) continue;
        int n = 3 + (int)(FaunaRand() % 3);
        if (n > room) n = room;
        int flock = ++g_flocks;
        for (int i = 0; i < n; ++i) {
            CVector p = g + RandomDir() * FaunaRandF(0.2f, 1.2f);
            float pz;
            if (!GroundAt(p, 1.0f, pz) || std::fabs(pz - z) > 0.5f) p = g, pz = z;
            Bird b;
            b.flock = flock;
            b.pos = {p.x, p.y, pz + kSitAbove};
            b.dir = RandomDir();
            b.wait = FaunaRandF(0.5f, 5.0f);
            g_birds.push_back(b);
        }
        return true;
    }
    return false;
}

void TakeOff(int flock, const CVector& from) {
    for (Bird& b : g_birds) {
        if (b.flock != flock || b.flying) continue;
        CVector away = CVector{b.pos.x - from.x, b.pos.y - from.y, 0}.Normalized();
        if (away.z > 0.5f) away = RandomDir();
        b.flying = true;
        b.dir = Turned(away, FaunaRandF(-35.0f, 35.0f));
        b.wait = FaunaRandF(0.0f, 0.3f);
        b.baseZ = b.pos.z;
        b.frame = 0, b.frameT = 0;
    }
}

// false: gone
bool Tick(Bird& b, const CVector& player, float dt) {
    float far = (b.pos - player).Length();
    if (!b.flying) {
        if (far > kGoneSitting) return false;
        b.wait -= dt;
        if (b.wait <= 0) {
            b.pecking = !b.pecking;
            b.wait = b.pecking ? FaunaRandF(0.5f, 1.2f) : FaunaRandF(5.0f, 8.0f);
            if (!b.pecking && FaunaRand() % 100 < 30) b.dir = Turned(b.dir, FaunaRand() % 2 ? 45.0f : -45.0f);
            b.frame = 0, b.frameT = 0;
        }
        if (b.pecking && (b.frameT += dt) >= 0.05f) b.frameT = 0, b.frame = (b.frame + 1) % 4;
        return true;
    }
    if (far > kGoneFlying || !OnCamera(b.pos, 0.5f)) return false;
    if (b.wait > 0) {
        b.wait -= dt;
        return true;
    }
    if ((b.frameT += dt) >= 0.08f) b.frameT = 0, b.frame = (b.frame + 1) % 3;
    float climbed = b.pos.z - b.baseZ;
    float ahead = climbed < kSteep ? 1.5f : 5.0f, up = climbed < kSteep ? 3.0f : 2.5f;
    if (climbed < kSteep) {
        // still low: turned from a wall, a car or a lamp post ahead (the climb goes on)
        CVector from = b.pos + CVector{0, 0, 0.1f};
        if (!LineClear(from, from + b.dir * 0.9f + CVector{0, 0, 0.3f}, true, true)) b.dir = Turned(b.dir, 30.0f), ahead = 0;
    }
    b.pos += b.dir * (ahead * dt) + CVector{0, 0, up * dt};
    return true;
}
}  // namespace

void ScanBirds(const CVector& player, int level) {
    if (level < 1 || level > 3) return;
    uint64_t now = NowMs();
    int room = kMaxBirds[level] - (int)g_birds.size();
    if (room < 3 || now - g_lastFlockMs < kFlockGapMs[level] || !Daytime() || Raining()) return;
    g_lastFlockMs = now;  // one try per gap, landed or not
    TryFlock(player, room);
}

void TickBirds(const CVector& player) {
    float dt = StepSeconds();
    if (dt <= 0 || g_birds.empty()) return;
    if (dt > 0.1f) dt = 0.1f;
    // what startles a flock: a threat near one of it, a shot it hears
    for (Bird& b : g_birds) {
        if (b.flying) continue;
        CVector from;
        if (ThreatWithin(b.pos, kStartle, &from)) TakeOff(b.flock, from);
        else if (ShotWithin(b.pos, kShotHeard)) TakeOff(b.flock, player);
    }
    for (size_t i = 0; i < g_birds.size();)
        if (Tick(g_birds[i], player, dt)) ++i;
        else g_birds.erase(g_birds.begin() + i);
}

void DrawBirds() {
    static constexpr int kPeck[] = {0, 1, 2, 1};
    void* sit[3] = {CritterClump(BIRD_SIT_1), CritterClump(BIRD_SIT_2), CritterClump(BIRD_SIT_3)};
    void* fly[3] = {CritterClump(BIRD_FLY_1), CritterClump(BIRD_FLY_2), CritterClump(BIRD_FLY_3)};
    for (const Bird& b : g_birds) {
        void* clump = b.flying ? fly[b.frame % 3] : sit[b.pecking ? kPeck[b.frame % 4] : 0];
        if (!clump) clump = b.flying ? fly[0] : sit[0];
        DrawCritter(clump, b.pos, b.dir * -1.0f, b.flying ? kFlyScale : kSitScale);  // the model looks along -Y
    }
}

void DropAllBirds() { g_birds.clear(); }

int BirdsNow() { return (int)g_birds.size(); }

}  // namespace coop::living
