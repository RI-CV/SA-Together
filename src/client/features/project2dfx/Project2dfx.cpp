// Project2DFX made in the mod (its SALodLights.asi not needed, 12.12): the street lamps, buildings, bridges and planes'
// lights seen across the city at night, and a longer view of the world.
//
// The lights: coop\data\lodlights.dat (Project2DFX's SALodLights.dat, by ThirteenAG, MIT: licenses\Project2DFX.txt)
// lists, by model, where its lights sit and their colour, size and reach. Every building and dummy of those models in
// the world gives its lights (looked for again every few seconds: the streamed ones come and go), drawn each night frame
// after the game's coronas with the game's own sprite buffer, not as coronas: the game's 64 coronas stay its own, and
// thousands of far lights fit. They fade in past the game's own lights (60 m) and out at their reach.
//
// The view: TheCamera's LOD distance multiplier (what the menu's "Draw distance" makes each frame), raised after
// CGame::Process, before the frame is drawn. Up to Project2DFX's own limit without Open Limit Adjuster (x1.5 the
// objects' distance): further, the renderer's lists of visible entities (1000 each, unchecked: 0x5534F2, 0x553526) and
// the one of the LODs to draw (0xC8E0E0, 1021) would be written past their end. The first two are moved to our own of
// 4000 (MoveLists): the LODs' lies right before the entities' and ran over it, near objects flickering under another
// mod's bigger LOD scale. The third stays, and the brake goes by it. The setting's 1 to 4 spans that room. The weather's far
// clip and fog stay the game's: Project2DFX's +500 m of view made the far LODs flicker from the air, already at +80 m
// (the depth buffer's precision; a nearer plane moved out to keep it cut what was by the camera and crashed, 13.12).
//
// SkyGfx (skygfx.asi, skygfx1.asi, skygfx2.asi) lives with it: it redoes the game's
// lighting, reflections and shadows, this module adds far lights and the objects' distance. Said in coop.log with whether
// the call to the coronas (0x53E18E) still comes here, the far lights' place: a plugin taking it would hide them.
//
// SALodLights.asi or SA.Project2DFX.asi running too: this module stays off (the same lights twice, the same values
// raised twice), said in coop.log.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/lib/memory/Memory.h"

namespace coop {

using namespace game;
using game::addr::TheCamera;

namespace {

struct LightDef {
    float ox, oy, oz;  // in the model's space
    uint8_t r, g, b, a;
    float size, reach;
    uint8_t blink;
    bool anyDistance;  // its NoDistance: seen from anywhere the view reaches
};

struct Light {
    float x, y, z;
    uint8_t r, g, b, a;
    float size, reach;
    uint8_t blink;
};

constexpr float kNear = 60.0f;          // nearer, the game's own lights of the detailed models
constexpr float kFadeIn = 50.0f;        // over this, past kNear
constexpr float kFarthest = 3000.0f;
constexpr uint64_t kScanMs = 3000;
constexpr float kMaxLodScale = 1.5f;    // Project2DFX's limits without Open Limit Adjuster

constexpr uintptr_t kBuildingPool = 0xB74498;  // CPools::ms_pBuildingPool, CBuilding 0x38 bytes
constexpr uintptr_t kDummyPool = 0xB744A0;     // CPools::ms_pDummyPool, CDummy 0x38 bytes
constexpr uintptr_t kFarClip = 0xB7C4F0;       // CTimeCycle::m_CurrentColours.m_fFarClip
constexpr uintptr_t kCurrArea = 0xB72914;      // CGame::currArea
constexpr uintptr_t kCutsceneRunning = 0xB5F851;  // CCutsceneMgr::ms_running
constexpr uintptr_t kStreamingUsed = 0x8E4CB4;    // CStreaming::ms_memoryUsed
constexpr uintptr_t kStreamingBudget = 0x8A5A80;  // CStreaming::ms_memoryAvailable (50 MB in the game)
constexpr uintptr_t kVisibleEntities = 0xB76844;  // CRenderer::ms_nNoOfVisibleEntities (list of 1000)
constexpr uintptr_t kVisibleLods = 0xB76840;      // CRenderer::ms_nNoOfVisibleLods (list of 1000)
constexpr uintptr_t kInvisibleEntities = 0xB7683C;  // CRenderer::ms_nNoOfInVisibleEntities
constexpr uintptr_t kLodsToDraw = 0xC8E0E0, kLodsToDrawEnd = 0xB745D0;  // the list of 8 bytes each, the pointer past its last
constexpr uintptr_t kLodDistScale = 0x8CD800;       // CRenderer::ms_lodDistScale: the menu's draw distance, up to 1.8
// The lists of 1000 are not checked by the game, and a view over Los Santos to the south-west filled 974 of them at x4
// (12.12): past 900 in the last frame, the extra view shrinks quickly; under 800 in both, it comes back over seconds
// (between them it stays: no back and forth). Never under the game's own view, never over F9's value.
constexpr int kBrakeOver = 900, kBrakeUnder = 800;
constexpr float kBrakeDown = 0.05f, kBrakeUp = 0.005f;
constexpr int kListSize = 4000, kEntitiesOver = 3600, kEntitiesUnder = 3200;  // the moved list of entities
constexpr float kMenuMostScale = 1.8f;
// The longer view asks for more models at once than the game's 50 MB hold: it let go of ones still seen and asked for
// them again, the map flickering between them and their LODs (seen at x3.5 over Los Santos, 12.12). 256 MB, what
// SilentPatch and Open Limit Adjuster give the 1.0 exe; never lowered (another mod's bigger value stays).
constexpr uint32_t kStreamingWanted = 256u * 1024 * 1024;
constexpr uint64_t kStatsMs = 30000;

std::unordered_map<int, std::vector<LightDef>> g_defs;  // by model index
std::vector<Light> g_lights;
bool g_tried = false, g_external = false;
uint64_t g_nextScan = 0, g_nextStats = 0;
uint32_t g_peakUsed = 0;
int g_peakVisible = 0, g_peakLods = 0, g_peakInvisible = 0;
float g_brake = 1.0f, g_lowestBrake = 1.0f;  // the share of F9's extra view in use
// with none of our extra left and a list still full (another mod's LOD scale), the whole scale comes down by this,
// never under what the menu's own longest view gives
float g_cut = 1.0f, g_lowestCut = 1.0f;
bool g_moved = false;
void* g_entities[kListSize];
void* g_lods[kListSize];

using VoidFn = void(__cdecl*)();
VoidFn g_origCoronasRender = nullptr;

using RenderStateSet = int(__cdecl*)(int state, void* value);
void SetState(int state, uintptr_t value) {
    auto set = *(RenderStateSet*)(Ref<uintptr_t>(0xC97B24) + 0x20);  // RwEngineInstance->dOpenDevice.fpRenderStateSet
    set(state, (void*)value);
}

bool Active() { return Cfg().project2dfx && g_tried && !g_external; }

// Another copy of Project2DFX loaded (the ASI loader names a module after its file, wherever it is)
const char* ExternalPlugin() {
    for (const char* name : {"SALodLights.asi", "SA.Project2DFX.asi", "Project2DFX.asi", "2dfx.asi"})
        if (GetModuleHandleA(name)) return name;
    return nullptr;
}

// The instructions with the two lists' addresses (an imm32 at +3 of each). All as the game has them, or none is touched:
// a limit adjuster moved them already, to a size of its own.
void MoveLists() {
    constexpr uintptr_t kEntities = 0xB75898, kLods = 0xB748F8;  // CRenderer::ms_aVisibleEntityPtrs, ms_aVisibleLodPtrs
    constexpr uintptr_t kEntitiesAt[] = {0x553526, 0x553941, 0x553A50, 0x553B00}, kLodsAt[] = {0x5534F2, 0x553920, 0x553CB0};
    bool own = true;
    for (uintptr_t at : kEntitiesAt) own = own && mem::Get<uint32_t>(at + 3) == kEntities;
    for (uintptr_t at : kLodsAt) own = own && mem::Get<uint32_t>(at + 3) == kLods;
    if (!own) return LOGW("Project2DFX: another mod moved the lists of visible entities: left to it");
    memcpy(g_entities, (void*)kEntities, 1000 * sizeof(void*));  // the last frame's, till the next are listed
    memcpy(g_lods, (void*)kLods, 1000 * sizeof(void*));
    for (uintptr_t at : kEntitiesAt) mem::Put(at + 3, (uint32_t)(uintptr_t)g_entities);
    for (uintptr_t at : kLodsAt) mem::Put(at + 3, (uint32_t)(uintptr_t)g_lods);
    g_moved = true;
    LOGI("Project2DFX: the lists of visible entities and LODs moved, 1000 -> %d each", kListSize);
}

void LoadDefinitions() {
    std::wstring path = Cfg().coopDir + L"data\\lodlights.dat";
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return LOGW("Project2DFX: no %s, no distant lights", WideToUtf8(path).c_str());
    char line[512];
    std::vector<LightDef>* current = nullptr;
    int models = 0, unknown = 0, lights = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\r' || line[0] == '\n') continue;
        if (line[0] == '%') {
            char name[64] = {};
            sscanf(line + 1, "%63s", name);
            int index = -1;
            current = nullptr;
            if (Call<0x4C5940, void*>(name, &index) && index >= 0) {  // CModelInfo::GetModelInfo by name
                current = &g_defs[index];
                ++models;
            } else {
                ++unknown;  // a model of a map mod, or Project2DFX's own entries
            }
            continue;
        }
        if (!current) continue;
        unsigned r, g, b, a;
        LightDef d{};
        int blink = 0, noDistance = 0, searchlight = 0;
        if (sscanf(line, "%u %u %u %u %f %f %f %f %f %d %d %d", &r, &g, &b, &a, &d.ox, &d.oy, &d.oz, &d.size, &d.reach, &blink,
                   &noDistance, &searchlight) < 9)
            continue;
        if (std::fabs(d.size - 0.45f) < 0.001f) continue;  // a traffic light: its colour is the game's state, not a fixed one
        d.r = (uint8_t)r, d.g = (uint8_t)g, d.b = (uint8_t)b, d.a = (uint8_t)a;
        d.blink = (uint8_t)std::clamp(blink, 0, 255);
        d.anyDistance = noDistance != 0;
        current->push_back(d);
        ++lights;
    }
    fclose(f);
    LOGI("Project2DFX: %d models with %d lights (%d of the list not in this game)", models, lights, unknown);
}

// Where an entity stands: its matrix, or its position and heading
void Place(uintptr_t e, float right[3], float fwd[3], float up[3], float pos[3]) {
    if (uintptr_t m = Ref<uintptr_t>(e + 0x14)) {  // CPlaceable::m_matrix
        for (int k = 0; k < 3; ++k)
            right[k] = Ref<float>(m + k * 4), fwd[k] = Ref<float>(m + 0x10 + k * 4), up[k] = Ref<float>(m + 0x20 + k * 4),
            pos[k] = Ref<float>(m + 0x30 + k * 4);
        return;
    }
    float h = Ref<float>(e + 0x10), c = std::cos(h), s = std::sin(h);
    right[0] = c, right[1] = s, right[2] = 0;
    fwd[0] = -s, fwd[1] = c, fwd[2] = 0;
    up[0] = 0, up[1] = 0, up[2] = 1;
    for (int k = 0; k < 3; ++k) pos[k] = Ref<float>(e + 0x04 + k * 4);
}

void Scan() {
    g_lights.clear();
    std::unordered_set<uint64_t> seen;  // a detailed model and its LOD give the same lights
    for (uintptr_t poolAt : {kBuildingPool, kDummyPool}) {
        auto* pool = Ref<CPoolHeader*>(poolAt);
        if (!pool || !pool->objects) continue;
        for (int i = 0; i < pool->size; ++i) {
            if (pool->byteMap[i] < 0) continue;
            uintptr_t e = (uintptr_t)pool->objects + (uintptr_t)i * 0x38;
            auto it = g_defs.find(Ref<uint16_t>(e + 0x22));  // m_nModelIndex
            if (it == g_defs.end() || Ref<uint8_t>(e + 0x33) != 0) continue;  // m_nAreaCode: outside only
            float right[3], fwd[3], up[3], pos[3];
            Place(e, right, fwd, up, pos);
            for (const LightDef& d : it->second) {
                Light l;
                l.x = pos[0] + right[0] * d.ox + fwd[0] * d.oy + up[0] * d.oz;
                l.y = pos[1] + right[1] * d.ox + fwd[1] * d.oy + up[1] * d.oz;
                l.z = pos[2] + right[2] * d.ox + fwd[2] * d.oy + up[2] * d.oz;
                uint64_t key = (uint64_t)(uint32_t)(int)std::lround(l.x * 2) << 40 ^
                               (uint64_t)(uint32_t)(int)std::lround(l.y * 2) << 20 ^ (uint64_t)(uint32_t)(int)std::lround(l.z * 2);
                if (!seen.insert(key).second) continue;
                l.r = d.r, l.g = d.g, l.b = d.b, l.a = d.a;
                l.size = d.size;
                l.reach = d.anyDistance ? kFarthest : std::clamp(d.reach * 1.5f, 0.0f, kFarthest);
                l.blink = d.blink;
                g_lights.push_back(l);
            }
        }
    }
}

// 0 by day, 1 at night: on from 20:00 to 6:00, an hour of fading either side
float Night() {
    float t = Ref<uint8_t>(0xB70153) + Ref<uint8_t>(0xB70152) / 60.0f;  // CClock::ms_nGameClockHours, ..Minutes
    if (t >= 20.0f || t < 6.0f) return 1.0f;
    if (t >= 19.0f) return t - 19.0f;
    if (t < 7.0f) return 7.0f - t;
    return 0.0f;
}

bool Outdoors() { return Ref<int32_t>(kCurrArea) == 0 && !Ref<uint8_t>(kCutsceneRunning); }

void DrawLights() {
    if (!Active() || g_lights.empty() || !core::IsInGame() || !Outdoors()) return;
    float night = Night();
    if (night <= 0.0f) return;
    uintptr_t tex = Ref<uintptr_t>(0xC3E000);  // CCoronas::gpCoronaTexture[0], "coronastar"
    if (!tex) return;
    uintptr_t cam = Ref<uintptr_t>(TheCamera + 0x14);
    float cx = cam ? Ref<float>(cam + 0x30) : Ref<float>(TheCamera + 4), cy = cam ? Ref<float>(cam + 0x34) : Ref<float>(TheCamera + 8),
          cz = cam ? Ref<float>(cam + 0x38) : Ref<float>(TheCamera + 12);
    float reachScale = std::clamp(Cfg().project2dfxCoronaDistance, 1.0f, 4.0f) / 2.5f;  // 2.5: Project2DFX's own reach
    float farClip = Ref<float>(kFarClip);
    uint64_t now = NowMs();

    SetState(8, 0);   // rwRENDERSTATEZWRITEENABLE: off
    SetState(6, 1);   // rwRENDERSTATEZTESTENABLE: hidden behind what is nearer
    SetState(12, 1);  // rwRENDERSTATEVERTEXALPHAENABLE
    SetState(10, 2);  // rwRENDERSTATESRCBLEND: rwBLENDONE
    SetState(11, 2);  // rwRENDERSTATEDESTBLEND: rwBLENDONE, light added as the coronas
    SetState(1, Ref<uintptr_t>(tex));  // rwRENDERSTATETEXTURERASTER: the texture's raster
    for (const Light& l : g_lights) {
        float dx = l.x - cx, dy = l.y - cy, dz = l.z - cz, d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < kNear * kNear) continue;
        float reach = std::min(l.reach * reachScale, std::min(kFarthest, farClip));
        if (d2 > reach * reach) continue;
        if (l.blink && (now / (500 + 100 * (uint64_t)l.blink)) % 2) continue;
        float d = std::sqrt(d2);
        float fade = std::min(1.0f, (d - kNear) / kFadeIn) * std::min(1.0f, (reach - d) / (reach * 0.2f));
        RwV3d at{l.x, l.y, l.z}, screen;
        float w, h;
        if (!Call<0x70CE30, bool>(&at, &screen, &w, &h, true, true)) continue;  // CSprite::CalcScreenCoors
        float radius = l.size * std::clamp(d / 150.0f, 1.0f, 6.0f);  // far ones grow to stay a few pixels
        uint8_t alpha = (uint8_t)std::clamp(l.a * night * fade, 0.0f, 255.0f);
        if (!alpha) continue;
        Call<0x70E4A0>(screen.x, screen.y, screen.z, w * radius, h * radius, l.r, l.g, l.b, (int16_t)255, 1.0f / screen.z,
                       alpha);  // CSprite::RenderBufferedOneXLUSprite
    }
    Call<0x70CF20>();  // CSprite::FlushSpriteBuffer
    SetState(8, 1);
    SetState(10, 5);  // rwBLENDSRCALPHA
    SetState(11, 6);  // rwBLENDINVSRCALPHA
}

void __cdecl HookCoronasRender() {
    g_origCoronasRender();
    DrawLights();
}

class Project2dfx : public Module {
public:
    const char* Name() const override { return "Project2DFX"; }
    void OnInstallHooks() override {
        mem::RedirectCallFn(0x53E18E, &HookCoronasRender, &g_origCoronasRender);  // RenderEffects -> CCoronas::Render
    }
    void OnPostProcess() override {
        if (!core::IsInGame()) return;
        if (!g_tried) {  // the models are known by now, and the other plugins loaded
            g_tried = true;
            if (const char* other = ExternalPlugin()) {
                g_external = true;
                LOGW("Project2DFX: %s is running: the mod's own distant lights and view stay off (the same thing twice)", other);
                return;
            }
            LoadDefinitions();
            for (const char* name : {"skygfx.asi", "skygfx1.asi", "skygfx2.asi"}) {
                if (!GetModuleHandleA(name)) continue;
                uintptr_t target = 0x53E18E + 5 + Ref<int32_t>(0x53E18E + 1);  // its call's destination
                if (target == (uintptr_t)&HookCoronasRender)
                    LOGI("Project2DFX: %s running too: they live together (the far lights are drawn after the coronas)", name);
                else
                    LOGW("Project2DFX: %s running too, and the call to the coronas no longer comes here (0x%08X): no "
                         "far lights", name, (unsigned)target);
            }
        }
        if (!Active()) return;
        static bool asked = false;  // now, with every plugin loaded, and once: they stay moved with F9's switch off
        if (!asked) asked = true, MoveLists();
        if (NowMs() >= g_nextScan) {
            Scan();
            g_nextScan = NowMs() + kScanMs;
        }
        if (Ref<uint32_t>(kStreamingBudget) < kStreamingWanted) {
            LOGI("Project2DFX: streaming memory %u -> %u MB", Ref<uint32_t>(kStreamingBudget) >> 20, kStreamingWanted >> 20);
            Ref<uint32_t>(kStreamingBudget) = kStreamingWanted;
        }
        // the peaks since the last line (the last frame's lists: drawn after this), to tell memory from the lists
        g_peakUsed = std::max(g_peakUsed, Ref<uint32_t>(kStreamingUsed));
        g_peakVisible = std::max(g_peakVisible, Ref<int32_t>(kVisibleEntities));
        int lods = std::max(Ref<int32_t>(kVisibleLods), (int)(Ref<uint32_t>(kLodsToDrawEnd) - kLodsToDraw) / 8);
        g_peakLods = std::max(g_peakLods, lods);
        g_peakInvisible = std::max(g_peakInvisible, Ref<int32_t>(kInvisibleEntities));
        int entities = Ref<int32_t>(kVisibleEntities);
        float leastCut = std::min(1.0f, kMenuMostScale / std::max(Ref<float>(kLodDistScale), 0.1f));
        if (entities > (g_moved ? kEntitiesOver : kBrakeOver) || lods > kBrakeOver) {
            if (g_brake > 0.0f) g_brake = std::max(0.0f, g_brake - kBrakeDown);
            else g_cut -= kBrakeDown;
        } else if (entities < (g_moved ? kEntitiesUnder : kBrakeUnder) && lods < kBrakeUnder) {
            if (g_cut < 1.0f) g_cut += kBrakeUp;
            else g_brake = std::min(1.0f, g_brake + kBrakeUp);
        }
        g_cut = std::clamp(g_cut, leastCut, 1.0f);
        g_lowestBrake = std::min(g_lowestBrake, g_brake);
        g_lowestCut = std::min(g_lowestCut, g_cut);
        if (NowMs() >= g_nextStats) {
            if (g_nextStats)
                LOGD("Project2DFX: peaks in 30 s: streaming %u of %u MB, visible %d entities of %d and %d LODs of 1000, "
                     "%d invisible; extra view down to %d%%, the whole to %d%%",
                     g_peakUsed >> 20, Ref<uint32_t>(kStreamingBudget) >> 20, g_peakVisible, g_moved ? kListSize : 1000, g_peakLods,
                     g_peakInvisible, (int)(g_lowestBrake * 100.0f + 0.5f), (int)(g_lowestCut * 100.0f + 0.5f));
            g_peakUsed = 0;
            g_peakVisible = g_peakLods = g_peakInvisible = 0;
            g_lowestBrake = g_brake, g_lowestCut = g_cut;
            g_nextStats = NowMs() + kStatsMs;
        }
        // the view, after the camera made this frame's value
        float t = (std::clamp(Cfg().project2dfxDrawDistance, 1.0f, 4.0f) - 1.0f) / 3.0f * g_brake;
        Ref<float>(TheCamera + 0xF0) *= (1.0f + (kMaxLodScale - 1.0f) * t) * g_cut;  // CCamera::m_fLODDistMultiplier
    }
    void OnGameShutdown() override {
        g_lights.clear();
        g_nextScan = g_nextStats = 0;
        g_brake = g_lowestBrake = g_cut = g_lowestCut = 1.0f;
    }
    static Project2dfx& Instance() {
        static Project2dfx m;
        return m;
    }
};

struct Reg {
    Reg() { core::RegisterModule(&Project2dfx::Instance()); }
} g_reg;

}  // namespace

}  // namespace coop
