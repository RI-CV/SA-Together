// Ambient life (LivingWorld.h).
#include "features/living-world/LivingWorld.h"

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "features/living-world/AssetLoader.h"
#include "features/living-world/BarLife.h"
#include "features/living-world/BirdSpawner.h"
#include "features/living-world/Fauna.h"
#include "features/living-world/PedAmbientBehavior.h"
#include "features/living-world/RatSpawner.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"

namespace coop::living {

namespace {
using namespace game;

constexpr int kCrowd = 212;          // live people in the pool (CPools::ms_pPedPool, 350 since 2.1.0: 85 of 140 times 2.5) past which nothing is added
constexpr uint64_t kScanMs = 400, kFaunaScanMs = 500;

int PeopleInPool() {
    CPoolHeader* pool = PedPool();
    int n = 0;
    for (int i = 0; pool && i < pool->size; ++i) n += pool->byteMap[i] >= 0;
    return n;
}

bool CutsceneOn() { return Ref<uint8_t>(0xB5F851) || Ref<uint8_t>(0xB5F850); }  // CCutsceneMgr::ms_running, ms_animLoaded

const char* PauseName(int p) {
    static const char* const kNames[] = {"none", "off", "a mission", "an interior", "a crowd", "a cutscene"};
    return kNames[p];
}
}  // namespace

LivingWorld& LivingWorld::Instance() {
    static LivingWorld m;
    return m;
}

void LivingWorld::OnInstallHooks() {
    InstallPedHooks();
    InstallBarMessages();
    InstallFaunaHooks();
}

void LivingWorld::Update() {
    int level = Cfg().livingWorld;
    CPlayerPed* me = core::IsPlayerReady() ? FindPlayerPed(0) : nullptr;
    Pause why = Pause::NONE;
    if (level < 1 || level > 3 || !me || m_noAssets) why = Pause::OFF;
    else if (CutsceneOn()) why = Pause::CUTSCENE;
    else if (core::IsOnMission()) why = Pause::MISSION;
    else if (me->AreaCode() != 0 && !InBarRoom(me)) why = Pause::INTERIOR;  // a bar's room is the one it goes on in
    else if (PeopleInPool() > kCrowd) why = Pause::CROWD;
    // the other games' people with a prop: drawn here whatever ours does (the models read for them once)
    if (me) {
        if (!m_loaded && CopiesWantAssets() && !CutsceneOn()) {
            m_loaded = true;
            if (!LoadAssets())
                LOGW("Living world: no prop in %s for the other players' people",
                     WideToUtf8(Cfg().coopDir + L"assets\\living").c_str());
        }
        TickCopies(why == Pause::NONE && m_active);
    }
    if (why != m_pause) {
        if (why != Pause::NONE && m_active) Shutdown();
        if (me) LOGI("Living world: %s", why == Pause::NONE ? "on" : Format("paused (%s)", PauseName((int)why)).c_str());
        m_pause = why;
    }
    if (why != Pause::NONE) return;
    // the files once, in a frame of the game out of a cutscene (the IFP's block before any cutscene's)
    if (!m_active) {
        if (!LoadAssets()) {
            m_noAssets = true;
            LOGW("Living world: no prop in %s, it stays off", WideToUtf8(Cfg().coopDir + L"assets\\living").c_str());
            return;
        }
        m_active = m_loaded = true;
    }
    CVector at = me->GetPosition();
    bool inBar = me->AreaCode() != 0;
    if (inBar != m_inBar) {
        // the street's life stays outside: its props, rats and birds go as our player comes into a bar's room
        if (inBar) DropAllPeds(true), DropAllRats(), DropAllBirds();
        LOGI("Living world: %s a bar's room", inBar ? "in" : "out of");
        m_inBar = inBar;
    }
    TickPeds();
    ScanThreats(at);
    UpdateBars(me, level, inBar);
    if (inBar) return;
    TickRats(at);
    TickBirds(at);
    if (uint64_t now = NowMs(); now - m_faunaMs >= kFaunaScanMs) {
        m_faunaMs = now;
        ScanRats(at, level);
        ScanBirds(at, level);
    }
    if (uint64_t now = NowMs(); now - m_scanMs >= kScanMs) {
        m_scanMs = now;
        ScanPeds(level);
        static uint64_t toldMs = 0;
        if (now - toldMs >= 30000) {
            toldMs = now;
            LOGD("Living world: level %d, %d people with a prop, %d in a routine, %d of the other players' people with a prop "
                 "(copies), %d rats, %d birds, bars %d cars %d people, %d in the pool", level, CarriedNow(), RoutinesNow(),
                 CopiesNow(), RatsNow(), BirdsNow(), BarCarsNow(), BarPeopleNow(), PeopleInPool());
        }
    }
}

void LivingWorld::Shutdown() {
    if (m_active)
        LOGI("Living world: %d props taken away, %d routines ended, %d rats and %d birds gone, bars: %d cars and %d people "
             "gone", CarriedNow(), RoutinesNow(), RatsNow(), BirdsNow(), BarCarsNow(), BarPeopleNow());
    DropAllBars(core::IsPlayerReady());
    ReleaseBarModels();
    DropAllPeds(core::IsPlayerReady());
    DropAllRats();
    DropAllBirds();
    ReleaseNativeBlocks();
    m_active = false;
}

void LivingWorld::OnGameShutdown() {
    DropAllBars(false);
    DropAllPeds(false);
    ForgetCopies();
    DropAllRats();
    DropAllBirds();
    m_active = false;
    m_pause = Pause::OFF;
}

void LivingWorld::OnGameExit() {
    DropAllBars(false);
    DropAllPeds(false);
    ForgetCopies();
    DropAllRats();
    DropAllBirds();
    FreeAssets();
    m_active = m_loaded = false;
}

void LivingWorld::OnSessionStart() { BarsSessionStart(); }
void LivingWorld::OnSessionEnd() {
    ForgetCopies();
    BarsSessionEnd();
}
void LivingWorld::OnPeerJoin(uint8_t id) {
    RetellPeds();
    BarsPeerJoin(id);
}
void LivingWorld::OnPeerResync(uint8_t id) {
    RetellPeds();
    BarsPeerResync(id);
}
void LivingWorld::OnPeerLeave(uint8_t id) { BarsPeerLeave(id); }

namespace {
struct Reg {
    Reg() { core::RegisterModule(&LivingWorld::Instance()); }
} g_reg;
}  // namespace

}  // namespace coop::living
