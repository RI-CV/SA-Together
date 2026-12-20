// The ambient life's files (AssetLoader.h).
#include "features/living-world/AssetLoader.h"

#include <windows.h>

#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "shared/config/Config.h"
#include "shared/game/Anim.h"

namespace coop::living {

namespace {
using namespace game;

constexpr size_t kMaxFileBytes = 2u << 20;  // ours are 72 KB at most

struct Model {
    const char* dff;
    const char* txd;
    int kind;              // a Prop, or a Critter when critter
    bool critter = false;  // the fauna's
    void* clump = nullptr;
    bool tried = false;
};
// The texture dictionaries are cut down to what these use (extract_living.py)
Model g_models[] = {
    {"case_peds", "living_case", BRIEFCASE},   {"case2_peds", "living_case", BRIEFCASE},
    {"case3_peds", "living_case", BRIEFCASE},  {"case11_peds", "living_case", BRIEFCASE},
    {"wcase_peds", "living_case", HANDBAG},    {"wcase2_peds", "living_case", HANDBAG},
    {"wcase4_peds", "living_case", HANDBAG},   {"shop_peds", "living_shop", SHOPPING},
    {"shop2_peds", "living_shop", SHOPPING},   {"shop3_peds", "living_shop", SHOPPING},
    {"shop4_peds", "living_shop", SHOPPING},   {"shop9_peds", "living_shop", SHOPPING},
    {"shop13_peds", "living_shop", SHOPPING},  {"newspaper", "living_paper", NEWSPAPER},
    {"newspaper2", "living_paper", NEWSPAPER}, {"newspaper3", "living_paper", NEWSPAPER},
    {"drink4_peds", "living_drink", COFFEE},   {"drink_peds", "living_drink", CUP},
    {"drink5_peds", "living_drink", BOTTLE},   {"cigar_peds", "living_misc", CIGARETTE},
    {"umb_peds", "living_misc", UMBRELLA},     {"umb_peds2", "living_misc", UMBRELLA},
    {"umb_peds3", "living_misc", UMBRELLA},    {"tool_peds", "living_tools", TOOLBOX},
    {"tool2_peds", "living_tools", TOOLBOX},
    // the fauna: their dictionaries whole (one texture each)
    {"ratqa", "living_rat", RAT_1, true},      {"ratqa2", "living_rat", RAT_2, true},
    {"bird_s1", "living_birds", BIRD_SIT_1, true}, {"bird_s2", "living_birds", BIRD_SIT_2, true},
    {"bird_s3", "living_birds", BIRD_SIT_3, true}, {"bird_f1", "living_birds", BIRD_FLY_1, true},
    {"bird_f2", "living_birds", BIRD_FLY_2, true}, {"bird_f3", "living_birds", BIRD_FLY_3, true},
};

struct Txd {
    std::string name;
    int slot = -1;  // made once for the game run, emptied after its models are read
};
std::vector<Txd> g_txds;
bool g_ifpTried = false;
int g_block = -1;
AssetStats g_stats;

struct RwMemory {
    uint8_t* start;
    uint32_t length;
};

std::wstring Folder() { return Cfg().coopDir + L"assets\\living\\"; }

bool ReadAsset(const std::string& file, std::vector<uint8_t>& out) {
    std::wstring path = Folder() + std::wstring(file.begin(), file.end());
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow > kMaxFileBytes)
        return false;
    if (!ReadFileBytes(path, out)) return false;
    g_stats.bytes += out.size();
    return true;
}

// CTxdStore::ms_pTxdPool: New() of a full one gives null, AddTxdSlot writes to it
bool TxdRoom() {
    auto* pool = Ref<uint8_t*>(0xC8800C);
    auto* flags = pool ? Field<uint8_t*>(pool, 4) : nullptr;
    int n = pool ? Field<int32_t>(pool, 8) : 0;
    for (int i = 0; flags && i < n; ++i)
        if (flags[i] & 0x80) return true;
    return false;
}

// the dictionary's textures read into its slot: -1 when it could not be
int LoadTxd(const char* name) {
    Txd* t = nullptr;
    for (Txd& x : g_txds)
        if (x.name == name) t = &x;
    if (!t) t = &g_txds.emplace_back(Txd{name});
    std::vector<uint8_t> bytes;
    if (!ReadAsset(std::string(name) + ".txd", bytes)) return LOGW("Living world: %s.txd is missing", name), -1;
    if (t->slot < 0) {
        if (!TxdRoom()) return LOGW("Living world: no texture slot left for %s", name), -1;
        t->slot = Call<0x731C80, int>(("coop_" + std::string(name)).c_str());  // CTxdStore::AddTxdSlot
    }
    RwMemory mem{bytes.data(), (uint32_t)bytes.size()};
    void* s = Call<0x7ECEF0, void*>(3, 1, &mem);  // RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD)
    bool ok = s && Call<0x731DD0, bool>(t->slot, s);  // CTxdStore::LoadTxd
    if (s) Call<0x7ECE20, int>(s, &mem);              // RwStreamClose
    if (!ok) return LOGW("Living world: %s.txd did not load", name), -1;
    ++g_stats.txds;
    return t->slot;
}

// A prop's or a critter's file: one clump, neither skinned (no bones to follow) nor with a collision of its own (the game's collision
// plugin gives it to the model being loaded: none here, OwnSkins.cpp). Read with its dictionary current.
void* LoadClump(const Model& m, int slot) {
    std::vector<uint8_t> bytes;
    if (!ReadAsset(std::string(m.dff) + ".dff", bytes)) return LOGW("Living world: %s.dff is missing", m.dff), nullptr;
    for (size_t i = 0; i + 4 <= bytes.size(); ++i)
        if (!memcmp(bytes.data() + i, "\xFA\xF2\x53\x02", 4)) return LOGW("Living world: %s.dff has a collision", m.dff), nullptr;
    Call<0x7316A0>();      // CTxdStore::PushCurrentTxd
    Call<0x7319C0>(slot);  // CTxdStore::SetCurrentTxd: its materials find their textures there
    RwMemory mem{bytes.data(), (uint32_t)bytes.size()};
    void* s = Call<0x7ECEF0, void*>(3, 1, &mem);
    void* clump = s && Call<0x7ED2D0, int>(s, 0x10, nullptr, nullptr) ? Call<0x74B420, void*>(s) : nullptr;  // RpClumpStreamRead
    if (s) Call<0x7ECE20, int>(s, &mem);
    Call<0x7316B0>();  // CTxdStore::PopCurrentTxd
    if (clump && Call<0x4C4DC0, bool>(clump)) {  // IsClumpSkinned
        Call<0x74A310>(clump);                   // RpClumpDestroy
        return LOGW("Living world: %s.dff is skinned, left out", m.dff), nullptr;
    }
    if (!clump) LOGW("Living world: %s.dff did not load", m.dff);
    return clump;
}

void LoadIfp() {
    g_ifpTried = true;
    if (Call<0x4D3990, int>(kAnimBlock) >= 0) return LOGW("Living world: the block name %s is taken", kAnimBlock);  // GetAnimationBlockIndex
    std::vector<uint8_t> bytes;
    if (!ReadAsset("living.ifp", bytes) || bytes.size() < 36 || memcmp(bytes.data(), "ANP3", 4))
        return LOGW("Living world: living.ifp is missing or not an IFP");
    int n = 0;
    memcpy(&n, bytes.data() + 32, 4);
    g_block = anim::LoadTailBlock(bytes, kAnimBlock, n);
    if (g_block == -2) LOGW("Living world: no room left at the animation table's end for %d animations", n);
    else if (g_block < 0) LOGW("Living world: the game did not take living.ifp");
    else LOGI("Living world: living.ifp as block %s (%d animations)", kAnimBlock, n);
}
}  // namespace

bool LoadAssets() {
    bool any = false;
    for (Model& m : g_models) {
        if (m.clump) any = true;
        if (m.tried) continue;
        // every model of the dictionary read while it is in its slot, the slot emptied after
        int slot = LoadTxd(m.txd);
        for (Model& o : g_models) {
            if (o.tried || strcmp(o.txd, m.txd)) continue;
            o.tried = true;
            if (slot >= 0 && (o.clump = LoadClump(o, slot))) ++(o.critter ? g_stats.critters : g_stats.models), any = true;
        }
        if (slot >= 0) Call<0x731E90>(slot);  // CTxdStore::RemoveTxd: the textures our materials hold stay
    }
    if (!g_ifpTried) LoadIfp();
    static bool told = false;
    if (!told) {
        told = true;
        int critters = 0;
        for (const Model& m : g_models) critters += m.critter;
        LOGI("Living world: %d of %d props and %d of %d fauna models read (%d dictionaries, %zu bytes)", g_stats.models,
             (int)std::size(g_models) - critters, g_stats.critters, critters, g_stats.txds, g_stats.bytes);
    }
    return any;
}

void FreeAssets() {
    for (Model& m : g_models)
        if (m.clump) Call<0x74A310>(m.clump), m.clump = nullptr;  // RpClumpDestroy: its textures' last references
}

bool AnimsReady() { return g_block >= 0 && anim::BlockLoaded(g_block); }

void* PropClump(Prop kind, uint32_t seed) {
    void* found[8];
    int n = 0;
    for (Model& m : g_models)
        if (!m.critter && m.kind == kind && m.clump && n < 8) found[n++] = m.clump;
    return n ? found[seed % n] : nullptr;
}

void* CritterClump(Critter frame) {
    for (Model& m : g_models)
        if (m.critter && m.kind == frame) return m.clump;
    return nullptr;
}

namespace {
void* __cdecl RenderAtomic(void* atomic, void*) {
    if (Field<uint8_t>(atomic, 2) & 0x04) Call<0x7491C0, void*>(atomic);  // rpATOMICRENDER: AtomicDefaultRenderCallBack
    return atomic;
}
}  // namespace

void DrawClump(void* clump, const CMatrix& m) {
    void* frame = Field<void*>(clump, 4);  // RpClumpGetFrame
    if (!frame) return;
    uint8_t* mod = (uint8_t*)frame + 0x10;  // RwFrame::modelling: right, flags, up, pad, at, pad, pos (CMatrix's first 0x40)
    memcpy(mod, &m, 0x40);
    Field<uint32_t>(mod, 0x0C) = 0;  // a scaled one is not orthonormal
    Call<0x7F0910>(frame);           // RwFrameUpdateObjects
    Call<0x749B70>(clump, (void*)&RenderAtomic, nullptr);  // RpClumpForAllAtomics
}

AssetStats Stats() { return g_stats; }

}  // namespace coop::living
