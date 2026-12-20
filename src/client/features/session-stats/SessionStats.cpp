// The players' figures of this session for the F2 window: time connected, deaths, people killed, vehicles destroyed,
// distances and money come in. Each game counts its own player's from the game's own stats as they grow (a load of the
// world, a death or a new game starts their count anew, never back) and says them every 5 s. Nothing is saved: a session's
// own, from zero each time.
#include "features/session-stats/SessionStats.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "common/api/protocol/Protocol.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/api/net-session/Session.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"

namespace coop::session_stats {

namespace {
using namespace game;

// CStats: 3 on foot, 4 by car, 5 by bike, 6 by boat, 8 by helicopter, 9 by plane (metres); 121 people wasted; 122 road
// vehicles, 123 boats, 124 planes and helicopters destroyed
constexpr uint16_t kFoot[] = {3}, kRoad[] = {4, 5}, kWater[] = {6}, kAir[] = {8, 9}, kKills[] = {121}, kWrecks[] = {122, 123, 124};

float Stat(uint16_t id) { return Call<0x558E40, float>(id); }  // CStats::GetStatValue

struct Grown {  // what a stat had at the last look
    float last = -1.0f;
    float Step(float now) {
        float d = last >= 0.0f && now > last && now - last < 100000.0f ? now - last : 0.0f;
        last = now;
        return d;
    }
};
template <size_t N> float Sum(const uint16_t (&ids)[N]) {
    float s = 0.0f;
    for (uint16_t id : ids) s += Stat(id);
    return s;
}

Figures g_ours;
double g_foot = 0, g_road = 0, g_water = 0, g_air = 0, g_kills = 0, g_wrecks = 0;
Grown g_gFoot, g_gRoad, g_gWater, g_gAir, g_gKills, g_gWrecks, g_gMoney;
bool g_dead = false;
uint64_t g_startMs = 0, g_lookMs = 0, g_sentMs = 0;
std::map<uint8_t, Figures> g_theirs;

void Rebase() { g_gFoot = g_gRoad = g_gWater = g_gAir = g_gKills = g_gWrecks = g_gMoney = {}; }

void Look() {
    CPlayerPed* me = FindPlayerPed(0);
    bool dead = me->Health() <= 0.0f;
    if (dead && !g_dead) ++g_ours.deaths;
    g_dead = dead;
    g_foot += g_gFoot.Step(Sum(kFoot));
    g_road += g_gRoad.Step(Sum(kRoad));
    g_water += g_gWater.Step(Sum(kWater));
    g_air += g_gAir.Step(Sum(kAir));
    g_kills += g_gKills.Step(Sum(kKills));
    g_wrecks += g_gWrecks.Step(Sum(kWrecks));
    float money = (float)PlayerInfos()[0].money;
    g_ours.earned += (int32_t)g_gMoney.Step(money);
    g_ours.footKm = (float)(g_foot / 1000.0), g_ours.roadKm = (float)(g_road / 1000.0);
    g_ours.waterKm = (float)(g_water / 1000.0), g_ours.airKm = (float)(g_air / 1000.0);
    g_ours.kills = (uint16_t)std::min(g_kills, 65535.0);
    g_ours.wrecked = (uint16_t)std::min(g_wrecks, 65535.0);
}

void Send() {
    Writer w(proto::G_SESSION_STATS);
    w.U32(g_ours.seconds);
    w.U16(g_ours.deaths);
    w.U16(g_ours.kills);
    w.U16(g_ours.wrecked);
    w.F32(g_ours.footKm);
    w.F32(g_ours.roadKm);
    w.F32(g_ours.waterKm);
    w.F32(g_ours.airKm);
    w.I32(g_ours.earned);
    Net().Send(proto::CH_RELIABLE, w);
}

void Handle(uint8_t from, Reader& r) {
    Figures f;
    f.seconds = r.U32();
    f.deaths = r.U16();
    f.kills = r.U16();
    f.wrecked = r.U16();
    f.footKm = r.F32();
    f.roadKm = r.F32();
    f.waterKm = r.F32();
    f.airKm = r.F32();
    f.earned = r.I32();
    if (!r.Ok() || from == Net().MyId()) return;
    for (float* km : {&f.footKm, &f.roadKm, &f.waterKm, &f.airKm})
        if (!std::isfinite(*km) || *km < 0.0f) *km = 0.0f;
    g_theirs[from] = f;
}

class SessionStats : public Module {
public:
    const char* Name() const override { return "SessionStats"; }
    void OnInstallHooks() override { Net().SetHandler(proto::G_SESSION_STATS, &Handle); }
    void OnSessionStart() override {
        g_ours = {};
        g_foot = g_road = g_water = g_air = g_kills = g_wrecks = 0;
        g_theirs.clear();
        g_startMs = NowMs();
        g_sentMs = 0;
        Rebase();
    }
    void OnSessionEnd() override { g_theirs.clear(); }
    void OnGameStarted() override { Rebase(); }  // a world loaded: its stats are another save's
    void OnPeerJoin(uint8_t) override { g_sentMs = 0; }
    void OnPeerLeave(uint8_t id) override { g_theirs.erase(id); }
    void OnPostProcess() override {
        if (!Net().Online()) return;
        g_ours.seconds = (uint32_t)((NowMs() - g_startMs) / 1000);
        if (!core::IsPlayerReady() || NowMs() - g_lookMs < 500) return;
        g_lookMs = NowMs();
        Look();
        if (NowMs() - g_sentMs < 5000 || Net().Peers().empty()) return;
        g_sentMs = NowMs();
        Send();
    }
};

SessionStats g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

bool Of(uint8_t id, Figures& f) {
    if (id == Net().MyId()) return f = g_ours, true;
    auto it = g_theirs.find(id);
    if (it == g_theirs.end()) return false;
    f = it->second;
    return true;
}

}  // namespace coop::session_stats
