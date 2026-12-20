// The group's wanted level, lightly shared: riding in one vehicle with a player more wanted than ours, or a partner within
// 60 m in the same interior gaining stars, brings ours up to the group's highest (CWanted::SetWantedLevelNoDrop: never
// down). Losing them stays each game's own: the police chase each player as before.
#include <algorithm>
#include <map>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/player/Players.h"
#include "shared/api/net-session/Session.h"
#include "shared/game/Game.h"
#include "shared/game/Script.h"
#include "shared/lib/core/Core.h"

namespace coop {

namespace {
using namespace game;

constexpr float kNear = 60.0f;
constexpr uint64_t kStepMs = 250;

int OurLevel(CPlayerPed* me) {
    void* wanted = me->PlayerData() ? me->Wanted() : nullptr;
    return wanted ? std::clamp(Field<int32_t>(wanted, 0x2C), 0, 6) : 0;  // CWanted::m_nWantedLevel
}

class SharedWanted : public Module {
public:
    const char* Name() const override { return "SharedWanted"; }
    void OnSessionEnd() override { m_seen.clear(); }
    void OnPeerLeave(uint8_t id) override { m_seen.erase(id); }

    void OnPostProcess() override {
        if (NowMs() - m_stepMs < kStepMs) return;
        m_stepMs = NowMs();
        if (!Net().Online() || !core::IsPlayerReady()) return;
        CPlayerPed* me = FindPlayerPed(0);
        if (me->Health() <= 0.0f || Ref<uint8_t>(0xB5F851) /* a cutscene */) return;
        CVehicle* ours = me->InVehicle() ? me->Vehicle() : nullptr;
        CVector at = me->GetPosition();
        int want = 0;
        const char* why = nullptr;
        for (const auto& [id, rp] : Players::Instance().All()) {
            if (!rp.hasState) continue;
            int level = rp.state.wanted;
            auto [seen, fresh] = m_seen.try_emplace(id, (uint8_t)level);  // first seen: what it has is not a gain
            bool gained = !fresh && level > seen->second;
            seen->second = (uint8_t)level;
            if (!level || (rp.state.flags & OnFootState::F_DEAD) || !rp.ped) continue;
            bool aboard = ours && rp.ped->InVehicle() && rp.ped->Vehicle() == ours;
            bool near = gained && rp.state.area == me->AreaCode() && (rp.ped->GetPosition() - at).Length() < kNear;
            if ((aboard || near) && level > want) want = level, why = aboard ? "same vehicle" : "partner nearby gained stars";
        }
        int now = OurLevel(me);
        if (want <= now) return;
        script::Cmd(0x010E).I(0).I(want).Run();  // ALTER_WANTED_LEVEL_NO_DROP (CWanted::SetWantedLevelNoDrop)
        LOGI("Shared wanted level: %d -> %d (%s)", now, want, why);
    }

    static SharedWanted& Instance() {
        static SharedWanted s;
        return s;
    }

private:
    uint64_t m_stepMs = 0;
    std::map<uint8_t, uint8_t> m_seen;  // each partner's stars at the last look: what it gained since
};

struct Reg {
    Reg() { core::RegisterModule(&SharedWanted::Instance()); }
} g_reg;
}  // namespace

}  // namespace coop
